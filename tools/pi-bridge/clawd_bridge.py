#!/usr/bin/env python3
"""
Clawd bridge — bere Claude naročniške limite (5h session, weekly) in jih
ponudi ESP-ju na lokalnem omrežju kot majhen JSON.

Samo standardna knjižnica Pythona (3.9+). Brez pip.

POZOR: uporablja NEURADNI interni endpoint (/api/oauth/usage) in Claude Code
OAuth refresh. Lahko se spremeni brez opozorila.

Izhodi: HTTP (za WiFi ESP) in/ali USB serial (ESP32-C3 na kablu).
Serial rabi pyserial (`pip install pyserial` ali `apt install python3-serial`).

Okoljske spremenljivke (vse opcijske):
  CLAWD_CRED_PATH   pot do credentials  (privzeto ~/.claude/.credentials.json)
  CLAWD_SERIAL      serijski port, npr. /dev/ttyACM0 ali COM13 (privzeto izklopljeno)
  CLAWD_SERIAL_S    interval pošiljanja na serial (privzeto 10)
  CLAWD_HTTP        1/0 — HTTP strežnik (privzeto 1, če CLAWD_SERIAL ni nastavljen, sicer 0)
  CLAWD_NO_REFRESH  1 = nikoli ne osvežuj tokena sam (ko Claude Code teče na istem
                    računalniku — da mu ne rotiramo refresh tokena)
  CLAWD_PORT        HTTP port            (privzeto 8080)
  CLAWD_BIND        naslov               (privzeto 0.0.0.0)
  CLAWD_POLL_S      interval branja      (privzeto 180)
  CLAWD_API_BASE    (privzeto https://api.anthropic.com)
  CLAWD_TOKEN_URLS  vejica-ločen seznam token endpointov
"""
import json
import logging
import os
import tempfile
import threading
import time
import urllib.error
import urllib.request
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

try:
    import fcntl                       # Linux / macOS
except ImportError:                    # Windows
    fcntl = None
    import msvcrt

CRED_PATH = os.path.expanduser(os.environ.get("CLAWD_CRED_PATH", "~/.claude/.credentials.json"))
PORT = int(os.environ.get("CLAWD_PORT", "8080"))
BIND = os.environ.get("CLAWD_BIND", "0.0.0.0")
POLL_S = max(60, int(os.environ.get("CLAWD_POLL_S", "180")))
SERIAL_PORT = os.environ.get("CLAWD_SERIAL", "").strip()
SERIAL_S = max(2, int(os.environ.get("CLAWD_SERIAL_S", "10")))
HTTP_ON = os.environ.get("CLAWD_HTTP", "0" if SERIAL_PORT else "1") == "1"
NO_REFRESH = os.environ.get("CLAWD_NO_REFRESH", "0") == "1"
API_BASE = os.environ.get("CLAWD_API_BASE", "https://api.anthropic.com").rstrip("/")
TOKEN_URLS = [u.strip() for u in os.environ.get(
    "CLAWD_TOKEN_URLS",
    "https://platform.claude.com/v1/oauth/token,"
    "https://api.anthropic.com/v1/oauth/token,"
    "https://console.anthropic.com/v1/oauth/token").split(",") if u.strip()]

CLIENT_ID = "9d1c250a-e61b-44d9-88ed-5944d1962f5e"   # Claude Code OAuth app
BETA = "oauth-2025-04-20"
UA = "clawd-bridge/1.0"
REFRESH_MARGIN_S = 300        # osveži 5 min pred potekom
HTTP_TIMEOUT = 15

log = logging.getLogger("clawd")
_state_lock = threading.Lock()
_state = {"ok": False, "err": "starting", "fetched": 0.0, "usage": None}


# ---------------------------------------------------------------- credentials
class AuthError(Exception):
    pass


def _lock_file():
    fd = os.open(CRED_PATH + ".lock", os.O_CREAT | os.O_RDWR, 0o600)
    if fcntl:
        fcntl.flock(fd, fcntl.LOCK_EX)
    else:
        msvcrt.locking(fd, msvcrt.LK_LOCK, 1)
    return fd


def _unlock_file(fd):
    try:
        if fcntl:
            fcntl.flock(fd, fcntl.LOCK_UN)
        else:
            os.lseek(fd, 0, 0)
            msvcrt.locking(fd, msvcrt.LK_UNLCK, 1)
    finally:
        os.close(fd)


def _read_creds():
    with open(CRED_PATH, "r", encoding="utf-8") as f:
        data = json.load(f)
    oauth = data.get("claudeAiOauth")
    if not oauth or "accessToken" not in oauth:
        raise AuthError("v credentials ni 'claudeAiOauth.accessToken' — si se prijavil s /login?")
    if not oauth["accessToken"]:
        raise AuthError("accessToken je prazen — prijavi se s `claude` → /login")
    return data, oauth


def _write_creds(data):
    d = os.path.dirname(CRED_PATH)
    fd, tmp = tempfile.mkstemp(dir=d, prefix=".cred.", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(data, f)
        os.chmod(tmp, 0o600)
        os.replace(tmp, CRED_PATH)          # atomarno
    except Exception:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def _http_json(url, method="GET", headers=None, body=None):
    h = {"User-Agent": UA, "Accept": "application/json"}
    h.update(headers or {})
    raw = None
    if body is not None:
        raw = json.dumps(body).encode()
        h["Content-Type"] = "application/json"
    req = urllib.request.Request(url, data=raw, headers=h, method=method)
    with urllib.request.urlopen(req, timeout=HTTP_TIMEOUT) as r:
        return json.loads(r.read().decode() or "{}")


def _refresh(data, oauth):
    rt = oauth.get("refreshToken")
    if not rt:
        raise AuthError("ni refreshToken — ponovno se prijavi s `claude` → /login")
    last = None
    for url in TOKEN_URLS:
        try:
            resp = _http_json(url, "POST", body={
                "grant_type": "refresh_token", "refresh_token": rt, "client_id": CLIENT_ID})
        except urllib.error.HTTPError as e:
            body = e.read()[:300]
            last = f"{url} → HTTP {e.code} {body!r}"
            log.warning("refresh ni uspel: %s", last)
            if b"invalid_grant" in body:  # refresh token zavrnjen — drug URL ne bo pomagal
                break
            continue
        except (urllib.error.URLError, TimeoutError, OSError) as e:
            last = f"{url} → {e}"
            log.warning("refresh ni uspel: %s", last)
            continue
        if "access_token" not in resp:
            last = f"{url} → odgovor brez access_token"
            continue
        oauth["accessToken"] = resp["access_token"]
        if resp.get("refresh_token"):          # rotacija refresh tokena
            oauth["refreshToken"] = resp["refresh_token"]
        if resp.get("expires_in"):
            oauth["expiresAt"] = int((time.time() + float(resp["expires_in"])) * 1000)
        data["claudeAiOauth"] = oauth
        _write_creds(data)
        log.info("token osvežen prek %s, velja do %s", url,
                 datetime.fromtimestamp(oauth.get("expiresAt", 0) / 1000).isoformat(timespec="minutes"))
        return oauth
    raise AuthError(f"refresh ni uspel ({last}) — ponovno se prijavi s `claude` → /login")


def get_token(force_refresh=False):
    fd = _lock_file()
    try:
        data, oauth = _read_creds()
        exp_s = (oauth.get("expiresAt") or 0) / 1000
        expiring = exp_s > 0 and exp_s - time.time() < REFRESH_MARGIN_S   # 0 = neznano
        if (force_refresh or expiring) and not NO_REFRESH:
            oauth = _refresh(data, oauth)
        elif force_refresh:
            raise AuthError("token zavrnjen, osveževanje izklopljeno (CLAWD_NO_REFRESH) — "
                            "uporabi Claude Code, da ga osveži, ali se ponovno prijavi")
        return oauth["accessToken"]
    finally:
        _unlock_file(fd)


# ---------------------------------------------------------------- usage
def _parse_reset(v):
    """resets_at je lahko ISO niz ali epoch (s ali ms). Vrne epoch sekunde ali None."""
    if v is None:
        return None
    if isinstance(v, (int, float)):
        return float(v) / 1000 if v > 1e11 else float(v)
    try:
        return datetime.fromisoformat(str(v).replace("Z", "+00:00")).timestamp()
    except ValueError:
        return None


def _window(raw, key):
    w = raw.get(key)
    if not isinstance(w, dict):
        return None
    util = w.get("utilization")
    if util is None:
        return None
    return {"used": round(float(util), 1), "reset": _parse_reset(w.get("resets_at"))}


def fetch_usage():
    token = get_token()
    hdr = lambda t: {"Authorization": f"Bearer {t}", "anthropic-beta": BETA}
    try:
        raw = _http_json(API_BASE + "/api/oauth/usage", headers=hdr(token))
    except urllib.error.HTTPError as e:
        if e.code != 401:
            raise
        log.info("401 na usage — prisilni refresh")
        raw = _http_json(API_BASE + "/api/oauth/usage", headers=hdr(get_token(force_refresh=True)))
    return {
        "five_hour": _window(raw, "five_hour"),
        "seven_day": _window(raw, "seven_day"),
        "raw_keys": sorted(raw.keys()),
        "raw": raw,
    }


def poller():
    backoff = POLL_S
    while True:
        try:
            u = fetch_usage()
            with _state_lock:
                _state.update(ok=True, err=None, fetched=time.time(), usage=u)
            log.info("5h %s%%  7d %s%%",
                     (u["five_hour"] or {}).get("used"), (u["seven_day"] or {}).get("used"))
            backoff = POLL_S
        except AuthError as e:
            with _state_lock:
                _state.update(ok=False, err=f"auth: {e}")
            log.error("%s", e)
            backoff = 900                      # brez nove prijave ne gre — ne tolči
        except urllib.error.HTTPError as e:
            with _state_lock:
                _state.update(ok=False, err=f"http {e.code}")
            log.error("usage HTTP %s: %r", e.code, e.read()[:300])
            backoff = min(backoff * 2, 1800)
        except Exception as e:                  # mreža, JSON …
            with _state_lock:
                _state.update(ok=False, err=f"{type(e).__name__}: {e}")
            log.exception("napaka pri branju")
            backoff = min(backoff * 2, 1800)
        time.sleep(backoff)


# ---------------------------------------------------------------- HTTP za ESP
def esp_payload():
    """Kompakten JSON. Časi so 'sekund do reseta', zato ESP ne rabi NTP."""
    now = time.time()
    with _state_lock:
        s = dict(_state)
    out = {"ok": s["ok"], "err": s["err"],
           "age_s": int(now - s["fetched"]) if s["fetched"] else -1}
    u = s["usage"] or {}
    for name, key in (("s5h", "five_hour"), ("w7d", "seven_day")):
        w = u.get(key)
        out[name] = w["used"] if w else None
        out[name + "_left"] = round(100 - w["used"], 1) if w else None
        out[name + "_reset_s"] = max(0, int(w["reset"] - now)) if w and w["reset"] else None
    return out


# ---------------------------------------------------------------- USB serial za ESP
def serial_line():
    """Vrstica za ESP32-C3: {"s5h":..,"s5h_reset_s":..,"w7d":..,"w7d_reset_s":..,"age_s":..}
    None, dokler ni prvih podatkov. Ob napaki pošiljamo stare vrednosti z rastočim age_s,
    da ESP sam pokaže 'ZASTARELO'."""
    p = esp_payload()
    if p["s5h"] is None and p["w7d"] is None:
        return None
    keys = ("s5h", "s5h_reset_s", "w7d", "w7d_reset_s", "age_s")
    out = {k: p[k] for k in keys if p.get(k) is not None}
    return (json.dumps(out, separators=(",", ":")) + "\n").encode()


def serial_writer():
    try:
        import serial                          # pyserial
    except ImportError:
        log.error("CLAWD_SERIAL nastavljen, manjka pyserial (pip install pyserial)")
        return
    port = None
    while True:
        try:
            if port is None:
                port = serial.Serial()
                port.port, port.baudrate, port.timeout = SERIAL_PORT, 115200, 0.5
                port.dtr = False               # DTR/RTS pred open() → C3 se ne resetira
                port.rts = False
                port.open()
                log.info("serial %s odprt", SERIAL_PORT)
                time.sleep(0.5)
                port.reset_input_buffer()
            line = serial_line()
            if line:
                port.write(line)
                deadline = time.time() + 1.0
                while time.time() < deadline:  # počakaj na ok/err, ostalo (boot log) ignoriraj
                    r = port.readline().strip()
                    if r in (b"ok", b"err"):
                        if r == b"err":
                            log.warning("ESP zavrnil vrstico: %r", line)
                        break
            time.sleep(SERIAL_S)
        except Exception as e:                 # odklop kabla, port zaseden …
            log.warning("serial %s: %s — ponovno čez 5 s", SERIAL_PORT, e)
            try:
                if port is not None:
                    port.close()
            except Exception:
                pass
            port = None
            time.sleep(5)


class Handler(BaseHTTPRequestHandler):
    def _send(self, code, obj):
        body = json.dumps(obj, separators=(",", ":")).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path in ("/", "/usage"):
            self._send(200, esp_payload())
        elif self.path == "/raw":                       # za razhroščevanje; brez tokena
            with _state_lock:
                u = _state["usage"]
            self._send(200, (u or {}).get("raw") or {})
        elif self.path == "/health":
            p = esp_payload()
            self._send(200 if p["ok"] and p["age_s"] < 3 * POLL_S else 503, p)
        else:
            self._send(404, {"err": "not found"})

    def log_message(self, fmt, *args):
        log.debug("%s %s", self.address_string(), fmt % args)


def main():
    logging.basicConfig(level=os.environ.get("CLAWD_LOG", "INFO"),
                        format="%(asctime)s %(levelname)s %(message)s")
    log.info("credentials: %s | poll %ds | http %s | serial %s | refresh %s", CRED_PATH, POLL_S,
             f"{BIND}:{PORT}" if HTTP_ON else "off", SERIAL_PORT or "off",
             "off" if NO_REFRESH else "on")
    threading.Thread(target=poller, daemon=True).start()
    if SERIAL_PORT:
        threading.Thread(target=serial_writer, daemon=True).start()
    if HTTP_ON:
        ThreadingHTTPServer((BIND, PORT), Handler).serve_forever()
    elif SERIAL_PORT:
        while True:
            time.sleep(3600)
    else:
        log.error("ni nobenega izhoda (CLAWD_HTTP=0 in brez CLAWD_SERIAL)")


if __name__ == "__main__":
    main()
