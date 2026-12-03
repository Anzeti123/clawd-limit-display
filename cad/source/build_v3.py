import trimesh, numpy as np, manifold3d as mf
from shapely.geometry import Polygon, MultiPolygon
import skimage.measure as skm

# ===================== PARAMETRI (mm) =====================
S          = 100.0/43.94   # širina telesa 100 mm
# zaslon (ležeče, header levo)
WIN_W, WIN_H = 45.0, 25.0      # okno = vidni del (točno po meri)
GLASS_L      = 49.0            # steklo skupaj s flex robom (rob desno)
PCB_W, PCB_H = 62.0, 29.0
HOLE_DX, HOLE_DY = 57.5, 25.5
GLASS_STACK  = 2.9   # steklo nad sprednjo stranjo PCB (7 - 1.6 PCB - 2.5 header)
WIN_GAP_TOP  = 2.5   # razmik okno -> očala
# ohišje
WALL, FRONT, LID_T = 2.5, 2.4, 2.0
REBATE = 1.5         # stena ob pokrovu (pokrov sede na 1 mm polico)
LID_CLR = 0.2
STANDOFF_D, PILOT_D = 4.5, 1.7      # M2 samorezni
BOSS_R, BOSS_STOP = 3.0, 10.0       # stebrički za pokrov, končajo 10 mm pred sprednjo steno
LID_HOLE, LID_CB_D, LID_CB_H = 2.4, 4.2, 1.0
# ESP ležišče (C3/S3 Super Mini 22.5 x 18)
ESP_W, ESP_L, RAIL_T, RAIL_H = 18.6, 23.0, 1.5, 3.0
USB_W, USB_H = 12.5, 8.5
RECESS_D, RECESS_OFF = 1.0, 0.2   # mm po povečavi (reža na stran)
# ==========================================================

src = trimesh.load('/mnt/user-data/uploads/Clawd_Mini_stls/obj_1_Cube.stl')
comps = src.split(only_watertight=False)
cubes = [c for c in comps if c.bounds[0][2] < 19.925]
gl = trimesh.util.concatenate([c for c in comps if c.bounds[0][2] >= 19.925])
Z0 = 19.93

# ---- enakomerna razporeditev nog (simetrično, enaki razmiki) ----
_body=[c for c in cubes if c.extents[0]>40][0].bounds
_legs=sorted([c for c in cubes if c.extents[1]>12 and c.extents[0]<7], key=lambda c:c.bounds[0][0])
_w=_legs[0].extents[0]
_m=((_legs[0].bounds[0][0]-_body[0][0])+(_body[1][0]-_legs[-1].bounds[1][0]))/2
_g=((_body[1][0]-_body[0][0])-4*_w-2*_m)/3
for i,c in enumerate(_legs):
    c.apply_translation([_body[0][0]+_m+i*(_w+_g)-c.bounds[0][0],0,0])
print('legs: margin %.2f gap %.2f (orig mm)'%(_m,_g))
def to_mf(t): return mf.Manifold(mf.Mesh(vert_properties=np.asarray(t.vertices,np.float32), tri_verts=np.asarray(t.faces,np.uint32)))
def to_tm(M): mm=M.to_mesh(); return trimesh.Trimesh(mm.vert_properties[:,:3], mm.tri_verts)
def box(x0,x1,y0,y1,z0,z1): return mf.Manifold.cube([x1-x0,y1-y0,z1-z0]).translate([x0,y0,z0])
def cyl(x,y,z0,z1,d,n=48): return mf.Manifold.cylinder(z1-z0,d/2,d/2,n).translate([x,y,z0])

# glasses -> polygons (original coords)
res=0.05; b=gl.bounds
xs=np.arange(b[0][0]-0.5,b[1][0]+0.5,res); ys=np.arange(b[0][1]-0.5,b[1][1]+0.5,res)
X,Y=np.meshgrid(xs,ys); o=np.c_[X.ravel(),Y.ravel(),np.full(X.size,30.0)]
loc,ri,_=gl.ray.intersects_location(o,np.tile([0,0,-1.0],(len(o),1)),multiple_hits=False)
H=np.zeros(X.size); H[ri]=loc[:,2]; H=H.reshape(X.shape)
base_top=np.median(H[(H>20)&(H<21.6)]); hl_top=np.median(H[H>21.6])
def polys(mask):
    g=None
    for c in sorted([Polygon(np.c_[xs[0]+c[:,1]*res, ys[0]+c[:,0]*res]).buffer(0) for c in skm.find_contours(mask.astype(float),0.5)],key=lambda p:-p.area):
        g=c if g is None else g.symmetric_difference(c)
    return g.simplify(0.04)
P_base=polys(H>20.5); P_hl=polys(H>21.6)
def extrude(g,z0,z1):
    M=None
    for p in (g.geoms if isinstance(g,MultiPolygon) else [g]):
        cs=[np.asarray(p.exterior.coords)[:-1]]+[np.asarray(i.coords)[:-1] for i in p.interiors]
        cs=[c if Polygon(c).exterior.is_ccw==(k==0) else c[::-1] for k,c in enumerate(cs)]
        e=mf.Manifold.extrude(mf.CrossSection(cs),z1-z0).translate([0,0,z0]); M=e if M is None else M+e
    return M

# body in original coords, then transform to frame: x center 0, y body-bottom 0, z back 0
B=None
for c in cubes: B = to_mf(c) if B is None else B+to_mf(c)
bb=[c for c in cubes if c.extents[0]>40][0].bounds
T=lambda M: M.translate([-(bb[0][0]+bb[1][0])/2, -bb[0][1], -bb[0][2]]).scale([S,S,S])
B=T(B); W=(bb[1][0]-bb[0][0])*S; Hh=(bb[1][1]-bb[0][1])*S; D=(bb[1][2]-bb[0][2])*S
G_rec = T(extrude(P_base.buffer(RECESS_OFF/S,join_style=2), bb[1][2]-RECESS_D/S, bb[1][2]+1))
gy0 = (P_base.bounds[1]-bb[0][1])*S
print(f'body W{W:.1f} H{Hh:.1f} D{D:.1f}, glasses bottom y {gy0:.1f}')

# screen geometry
wcy = gy0/2; wy0, wy1 = wcy-WIN_H/2, wcy+WIN_H/2   # okno na sredini pod očali
wx0, wx1 = -WIN_W/2, WIN_W/2
glass_x0 = wx0                       # vidni del je na strani headerja (levo)
pcb_cx = glass_x0 + GLASS_L/2        # steklo centrirano na PCB
pcb_x0, pcb_x1 = pcb_cx-PCB_W/2, pcb_cx+PCB_W/2
pcb_y0, pcb_y1 = wcy-PCB_H/2, wcy+PCB_H/2
fin = D-FRONT                         # notranja ploskev sprednje stene
print(f'PCB x[{pcb_x0:.2f},{pcb_x1:.2f}] y[{pcb_y0:.2f},{pcb_y1:.2f}]  cavity x[{-W/2+WALL:.2f},{W/2-WALL:.2f}] y[{WALL:.2f},{Hh-WALL:.2f}]')
assert pcb_x0 > -W/2+WALL+0.3 and pcb_x1 < W/2-WALL-0.3 and pcb_y0 > WALL+0.3 and pcb_y1 < Hh-WALL-0.3

# cavity + rebate
cx0,cx1,cy0,cy1 = -W/2+WALL, W/2-WALL, WALL, Hh-WALL
B = B - box(cx0,cx1,cy0,cy1,LID_T-0.01,fin)
B = B - box(-W/2+REBATE,W/2-REBATE,REBATE,Hh-REBATE,-1,LID_T)
# lid bosses (corners)
bosses=[(cx0+BOSS_R,cy0+BOSS_R,-1,-1),(cx1-BOSS_R,cy0+BOSS_R,1,-1),(cx0+BOSS_R,cy1-BOSS_R,-1,1),(cx1-BOSS_R,cy1-BOSS_R,1,1)]
bz1 = fin-BOSS_STOP
for x,y,sx,sy in bosses:
    col = cyl(x,y,LID_T,bz1,2*BOSS_R) + box(min(x,x+sx*BOSS_R*1.2),max(x,x+sx*BOSS_R*1.2),min(y,y+sy*BOSS_R*1.2),max(y,y+sy*BOSS_R*1.2),LID_T,bz1) \
          + box(min(x,x+sx*BOSS_R*1.2),max(x,x+sx*BOSS_R*1.2),y-BOSS_R,y+BOSS_R,LID_T,bz1) + box(x-BOSS_R,x+BOSS_R,min(y,y+sy*BOSS_R*1.2),max(y,y+sy*BOSS_R*1.2),LID_T,bz1)
    cx_, cy_ = (cx1 if sx>0 else cx0), (cy1 if sy>0 else cy0)
    foot = cyl(x,y,bz1-0.5,bz1,2*BOSS_R) + box(min(x,cx_),max(x,cx_),min(y,cy_),max(y,cy_),bz1-0.5,bz1)
    tip = box(cx_-0.3*sx-0.01 if sx<0 else cx_-0.3, cx_+0.3 if sx<0 else cx_+0.01, cy_-0.3 if sy>0 else cy_-0.01, cy_+0.01 if sy>0 else cy_+0.3, bz1+6.5, bz1+6.6)
    gus = mf.Manifold.batch_hull([foot, tip])
    B = (B + col + gus) - cyl(x,y,LID_T-0.1,LID_T+10,PILOT_D)
# display standoffs
holes=[(pcb_cx+sx*HOLE_DX/2, wcy+sy*HOLE_DY/2) for sx in (-1,1) for sy in (-1,1)]
for x,y in holes:
    B = B + cyl(x,y,fin-GLASS_STACK,fin+0.01,STANDOFF_D)
    B = B - cyl(x,y,fin-GLASS_STACK-0.1,fin+FRONT-1.0,PILOT_D)
# window, glasses recess, USB slot
B = B - box(wx0,wx1,wy0,wy1,fin-0.5,D+1)
B = B - G_rec


# ---- kabelski kanal skozi desno zunanjo nogo + stojalo za ESP ----
legs=[c for c in cubes if c.extents[1]>12 and c.extents[0]<7]
lc=max(legs,key=lambda c:c.bounds.mean(0)[0]).bounds
lx = ((lc[0][0]+lc[1][0])/2-(bb[0][0]+bb[1][0])/2)*S
lz0, lz1 = (lc[0][2]-bb[0][2])*S, (lc[1][2]-bb[0][2])*S
lyb = (lc[0][1]-bb[0][1])*S                      # dno noge (negativno)
lzc = (lz0+lz1)/2
CH_X, CH_Z, FOOT, SLOT = 8.5, 14.0, 4.0, 5.0
B = B - box(lx-CH_X/2,lx+CH_X/2,lyb+FOOT,WALL+0.6,lzc-CH_Z/2,lzc+CH_Z/2)       # kanal za vtič
B = B - box(lx-SLOT/2,lx+SLOT/2,lyb+FOOT,0.0,lz0-1,lzc)                         # reža zadaj za kabel
ESP_T, ESP_COMP, ESP_WW, ESP_LL, ESP_Y0 = 1.0, 1.6, 18.0, 22.5, 9.0
fin_face = lx - ESP_T - ESP_COMP                  # USB center = sredina noge
FIN_T = 2.0
fy1 = ESP_Y0+ESP_LL+3
print(f'leg x{lx:.1f} z[{lz0:.1f},{lz1:.1f}] bottom y{lyb:.1f}; fin face x{fin_face:.1f}; plug length avail {ESP_Y0-(lyb+FOOT):.1f} mm')

# lid
lx0,lx1,ly0,ly1 = -W/2+REBATE+LID_CLR, W/2-REBATE-LID_CLR, REBATE+LID_CLR, Hh-REBATE-LID_CLR
L = box(lx0,lx1,ly0,ly1,0,LID_T)
for x,y,_,_ in bosses:
    L = L - cyl(x,y,-1,LID_T+1,LID_HOLE) - cyl(x,y,-1,LID_CB_H,LID_CB_D)
# glasses
G = T(extrude(P_base,Z0,base_top) + extrude(P_hl,base_top-0.01,hl_top)).translate([0,0,0])
body=to_tm(B); lid=to_tm(L); glasses=to_tm(G)
# print orientation: body face-down, lid inner face up, glasses flat
body.apply_transform(trimesh.transformations.rotation_matrix(np.pi,[0,1,0])); body.apply_translation(-body.bounds[0])
lid.apply_translation(-lid.bounds[0]); glasses.apply_translation(-glasses.bounds[0])
for n,t in [('telo',body),('pokrov',lid),('ocala',glasses)]:
    print(n, t.is_watertight, t.is_volume, t.extents.round(2), round(t.volume/1000,1),'cm3')
body.export('Clawd_Mini_v3_telo.stl'); lid.export('Clawd_Mini_v3_pokrov.stl'); glasses.export('Clawd_Mini_v3_ocala.stl')
s2=trimesh.load('/mnt/user-data/uploads/Clawd_Mini_stls/obj_2_Cube.stl'); s2.apply_scale(S); s2.apply_translation(-s2.bounds[0]); s2.export('Clawd_Mini_v3_napis.stl')
# also assembled preview (not for print)
asm = to_tm(B + L + G + box(pcb_x0,pcb_x1,pcb_y0,pcb_y1,fin-GLASS_STACK-1.6,fin-GLASS_STACK))
asm.export('preview_asm.stl')
print('window y', round(wy0,2), round(wy1,2), 'PCB z', round(fin-GLASS_STACK-1.6,2), 'cavity depth for electronics', round(fin-GLASS_STACK-1.6-LID_T,1))
pcbbox = box(pcb_x0,pcb_x1,pcb_y0,pcb_y1,fin-GLASS_STACK-1.6,fin-GLASS_STACK-0.01)
glassbox = box(glass_x0,glass_x0+GLASS_L,wcy-12.5,wcy+12.5,fin-GLASS_STACK,fin-0.01)
print('collisions PCB/glass with body:', round((B^pcbbox).volume(),3), round((B^glassbox).volume(),3))
# kontrola reže očala/vdolbina
_g = to_tm(T(extrude(P_base,Z0,base_top))); _r = to_tm(G_rec)
print('glasses footprint', _g.extents[:2].round(2), ' recess', _r.extents[:2].round(2), ' depth', round(D-_r.bounds[0][2],2))
_sg = trimesh.path.polygons.projected(_g, normal=[0,0,1]); _sr = trimesh.path.polygons.projected(_r, normal=[0,0,1])
print('min gap per side', round(_sr.exterior.distance(_sg) if _sr.contains(_sg) else -1,3))
