#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <algorithm>
struct Vec3 { float x, y, z; };
static constexpr float PI = 3.14159265f, PSI = 0.61803399f;
static float g_yaw = 0.35f, g_pitch = 0.48f, g_eyeOpen = 0.62f, g_phase = 0.0f, g_xI = 0.36f, g_vI = 0.0f;
static bool g_drag = false, g_auto = true;
static POINT g_last{};
POINT proj(Vec3 p, int cx, int cy, float sc){
 float x1 = p.x * cosf(g_yaw) - p.y * sinf(g_yaw);
 float y1 = p.x * sinf(g_yaw) + p.y * cosf(g_yaw);
 float y2 = y1 * cosf(g_pitch) - p.z * sinf(g_pitch);
 float z2 = y1 * sinf(g_pitch) + p.z * cosf(g_pitch);
 float d = 480.0f / (480.0f + y2);
 return { cx + (int)(x1 * sc * d), cy - (int)(z2 * sc * d) };
}
// Раскрытие центрального глазка в точке перегиба R(0,0) (t около PI)
float center_eye_env(float t){
 float d = t - PI;
 while(d > PI) d -= 2.0f * PI;
 while(d < -PI) d += 2.0f * PI;
 float u = d / 0.45f;
 return (std::fabs(u) < 1.0f) ? (g_eyeOpen * cosf(0.5f * PI * u)) : 0.0f;
}
// Лента Мёбиуса в виде бесконечности + двухволновая формула чаш Z- и Z
Vec3 infinity_mobius_pt(float t, float s, float slitSide){
 float a = 155.0f, b = 78.0f, wBase = 34.0f;
 float cx = a * sinf(t);
 float cy = b * sinf(2.0f * t);
 // Твоя формула двух чаш: Z- слева (x < 0) и Z справа (x > 0), перегиб в R(0,0)
 float wellZ = -42.0f * sinf(2.0f * t);
 float env = center_eye_env(t);
 float localS = s + slitSide * env;
 float twist = 0.5f * t;
 float nx = -sinf(t) * 0.35f, ny = cosf(t);
 float len = std::hypot(nx, ny); nx /= len; ny /= len;
 float w = wBase * localS;
 return {
  cx + w * cosf(twist) * nx,
  cy + w * cosf(twist) * ny,
  wellZ + w * sinf(twist)
 };
}
void draw_dot(HDC h, POINT p, int r, COLORREF c){ HBRUSH b=CreateSolidBrush(c); HPEN pn=CreatePen(PS_SOLID,1,RGB(255,255,255)); HGDIOBJ ob=SelectObject(h,b),op=SelectObject(h,pn); Ellipse(h,p.x-r,p.y-r,p.x+r,p.y+r); SelectObject(h,ob); SelectObject(h,op); DeleteObject(b); DeleteObject(pn); }
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp){
 if(msg==WM_LBUTTONDOWN){ g_drag=true; g_last={(short)LOWORD(lp),(short)HIWORD(lp)}; SetCapture(hwnd); return 0; }
 if(msg==WM_LBUTTONUP){ g_drag=false; ReleaseCapture(); return 0; }
 if(msg==WM_MOUSEMOVE && g_drag){ POINT cur{(short)LOWORD(lp),(short)HIWORD(lp)}; g_yaw+=(cur.x-g_last.x)*0.01f; g_pitch=std::clamp(g_pitch+(cur.y-g_last.y)*0.01f,-1.45f,1.45f); g_last=cur; InvalidateRect(hwnd,nullptr,FALSE); return 0; }
 if(msg==WM_MOUSEWHEEL){ g_eyeOpen=std::clamp(g_eyeOpen+((short)HIWORD(wp)>0?0.05f:-0.05f),0.0f,0.95f); InvalidateRect(hwnd,nullptr,FALSE); return 0; }
 if(msg==WM_KEYDOWN){
  if(wp==VK_SPACE) g_auto=!g_auto;
  if(wp==VK_UP) g_eyeOpen=std::clamp(g_eyeOpen+0.05f,0.0f,0.95f);
  if(wp==VK_DOWN) g_eyeOpen=std::clamp(g_eyeOpen-0.05f,0.0f,0.95f);
  if(wp==VK_ESCAPE) DestroyWindow(hwnd);
  InvalidateRect(hwnd,nullptr,FALSE); return 0;
 }
 if(msg==WM_TIMER){
  if(g_auto){ g_phase+=0.025f; if(g_phase>4.0f*PI) g_phase-=4.0f*PI; }
  // Свободно плавающий шарнир I(t) на правой оси X
  float force = 0.45f * sinf(g_phase * 0.5f) - 2.8f * g_vI;
  g_vI += force * 0.025f; g_xI = std::clamp(g_xI + g_vI * 0.025f, 0.18f, 0.72f);
  InvalidateRect(hwnd,nullptr,FALSE); return 0;
 }
 if(msg==WM_PAINT){
  PAINTSTRUCT ps; HDC hdc=BeginPaint(hwnd,&ps); RECT rc; GetClientRect(hwnd,&rc);
  HDC mem=CreateCompatibleDC(hdc); HBITMAP bmp=CreateCompatibleBitmap(hdc,rc.right,rc.bottom); SelectObject(mem,bmp);
  HBRUSH bg=CreateSolidBrush(RGB(14,16,22)); FillRect(mem,&rc,bg); DeleteObject(bg);
  int cx=rc.right/2, cy=rc.bottom/2+20; float sc=1.12f;
  // 1. Евклидовы оси X, Y через R(0,0) и секущая +Y -> I(t) -> Y в правой чаше Z
  HPEN pAx=CreatePen(PS_DOT,1,RGB(85,95,115)); SelectObject(mem,pAx);
  POINT ax0=proj({-190,0,0},cx,cy,sc), ax1=proj({190,0,0},cx,cy,sc); MoveToEx(mem,ax0.x,ax0.y,nullptr); LineTo(mem,ax1.x,ax1.y);
  POINT ay0=proj({0,-115,0},cx,cy,sc), ay1=proj({0,115,0},cx,cy,sc); MoveToEx(mem,ay0.x,ay0.y,nullptr); LineTo(mem,ay1.x,ay1.y);
  DeleteObject(pAx);
  float xI_3d = g_xI * 155.0f;
  float xY_3d = std::clamp(xI_3d + 52.0f, 55.0f, 148.0f);
  float yY_3d = -68.0f * sinf(xY_3d / 155.0f * PI);
  HPEN pSec=CreatePen(PS_SOLID,2,RGB(245,215,85)); SelectObject(mem,pSec);
  POINT sTop=proj({0.0f, 92.0f, 18.0f},cx,cy,sc), sI=proj({xI_3d, 0.0f, 0.0f},cx,cy,sc), sY=proj({xY_3d, yY_3d, -28.0f},cx,cy,sc);
  MoveToEx(mem,sTop.x,sTop.y,nullptr); LineTo(mem,sI.x,sI.y); LineTo(mem,sY.x,sY.y);
  DeleteObject(pSec);
  // 2. Бесконечность Мёбиуса + глазок сплесня в центре R(0,0)
  HPEN pWellL=CreatePen(PS_SOLID,1,RGB(255,135,65)), pWellR=CreatePen(PS_SOLID,1,RGB(65,195,255));
  HPEN pSlitTop=CreatePen(PS_SOLID,3,RGB(70,245,165)), pSlitBot=CreatePen(PS_SOLID,3,RGB(255,155,70));
  HPEN pRim=CreatePen(PS_SOLID,2,RGB(220,238,255)), pTuck=CreatePen(PS_SOLID,3,RGB(255,230,85)), pSeize=CreatePen(PS_SOLID,2,RGB(225,110,255));
  int N=240;
  for(int i=0;i<N;++i){
   float t0=2.0f*PI*i/N, t1=2.0f*PI*(i+1)/N;
   float env=center_eye_env(t0);
   bool leftBranch = (sinf(t0) < 0.0f);
   if(env>0.02f){
    POINT a0=proj(infinity_mobius_pt(t0, 1.0f, 0.35f),cx,cy,sc), a1=proj(infinity_mobius_pt(t0, 0.0f, 1.0f),cx,cy,sc);
    POINT b0=proj(infinity_mobius_pt(t0,-1.0f,-0.35f),cx,cy,sc), b1=proj(infinity_mobius_pt(t0, 0.0f,-1.0f),cx,cy,sc);
    SelectObject(mem,leftBranch?pWellL:pWellR); MoveToEx(mem,a0.x,a0.y,nullptr); LineTo(mem,a1.x,a1.y); MoveToEx(mem,b0.x,b0.y,nullptr); LineTo(mem,b1.x,b1.y);
    POINT st0=proj(infinity_mobius_pt(t0,0.0f, 1.0f),cx,cy,sc), st1=proj(infinity_mobius_pt(t1,0.0f, 1.0f),cx,cy,sc);
    POINT sb0=proj(infinity_mobius_pt(t0,0.0f,-1.0f),cx,cy,sc), sb1=proj(infinity_mobius_pt(t1,0.0f,-1.0f),cx,cy,sc);
    SelectObject(mem,pSlitTop); MoveToEx(mem,st0.x,st0.y,nullptr); LineTo(mem,st1.x,st1.y);
    SelectObject(mem,pSlitBot); MoveToEx(mem,sb0.x,sb0.y,nullptr); LineTo(mem,sb1.x,sb1.y);
   } else {
    POINT e1=proj(infinity_mobius_pt(t0, 1.0f,0.0f),cx,cy,sc), e2=proj(infinity_mobius_pt(t0,-1.0f,0.0f),cx,cy,sc);
    SelectObject(mem,leftBranch?pWellL:pWellR); MoveToEx(mem,e1.x,e1.y,nullptr); LineTo(mem,e2.x,e2.y);
   }
   POINT r0=proj(infinity_mobius_pt(t0,1.0f,env>0.02f?0.35f:0.0f),cx,cy,sc), r1=proj(infinity_mobius_pt(t1,1.0f,center_eye_env(t1)>0.02f?0.35f:0.0f),cx,cy,sc);
   SelectObject(mem,pRim); MoveToEx(mem,r0.x,r0.y,nullptr); LineTo(mem,r1.x,r1.y);
  }
  // Жёлтый поток второго круга вплетается прямо в раскрытый глазок R(0,0)
  SelectObject(mem,pTuck);
  for(int i=0;i<60;++i){
   float u0=-0.42f+0.84f*i/60, u1=-0.42f+0.84f*(i+1)/60;
   POINT q0=proj(infinity_mobius_pt(u0,0.0f,0.0f),cx,cy,sc), q1=proj(infinity_mobius_pt(u1,0.0f,0.0f),cx,cy,sc);
   MoveToEx(mem,q0.x,q0.y,nullptr); LineTo(mem,q1.x,q1.y);
  }
  // Фиолетовая обмотка (Seizing) на выходе из центрального глазка в правую чашу Z
  SelectObject(mem,pSeize);
  for(int k=0;k<5;++k){ float ts=0.38f+k*0.03f; POINT w0=proj(infinity_mobius_pt(ts,1.05f,0.0f),cx,cy,sc), w1=proj(infinity_mobius_pt(ts,-1.05f,0.0f),cx,cy,sc); MoveToEx(mem,w0.x,w0.y,nullptr); LineTo(mem,w1.x,w1.y); }
  // Ключевые узлы и бегущий сигнал
  draw_dot(mem,proj({0,0,0},cx,cy,sc),5,RGB(255,255,255));
  draw_dot(mem,sI,6,RGB(230,110,255));
  draw_dot(mem,sY,6,RGB(90,250,160));
  draw_dot(mem,proj(infinity_mobius_pt(g_phase,0.0f,0.0f),cx,cy,sc),6,RGB(255,235,90));
  SetBkMode(mem,TRANSPARENT); HFONT f=CreateFontA(14,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,"Consolas"); SelectObject(mem,f);
  char h1[150]; std::snprintf(h1,150,"Infinity Mobius + Twin-Well (Z-/Z) + Center Eye Splice at R(0,0) | Eye=%.2f | Pivot I=%.2f | Wheel: Eye | Drag: 3D",g_eyeOpen,g_xI);
  SetTextColor(mem,RGB(130,235,255)); TextOutA(mem,12,10,h1,(int)strlen(h1));
  auto lbl=[&](Vec3 p,int dx,int dy,const char* t,COLORREF c){ POINT q=proj(p,cx,cy,sc); SetTextColor(mem,c); TextOutA(mem,q.x+dx,q.y+dy,t,(int)strlen(t)); };
  lbl({0,0,0},-22,-22,"R(0,0) Eye Splice",RGB(95,250,175));
  lbl({xI_3d,0,0},6,-20,"I (Pivot)",RGB(235,135,255));
  lbl({xY_3d,yY_3d,-28},8,2,"Y (Slope)",RGB(95,255,165));
  lbl({-115,0,35},-18,-18,"Z- (Left Well)",RGB(255,155,85));
  lbl({ 115,0,-35},-18,10,"Z (Right Well)",RGB(95,215,255));
  BitBlt(hdc,0,0,rc.right,rc.bottom,mem,0,0,SRCCOPY);
  DeleteObject(f); DeleteObject(pWellL); DeleteObject(pWellR); DeleteObject(pSlitTop); DeleteObject(pSlitBot); DeleteObject(pRim); DeleteObject(pTuck); DeleteObject(pSeize); DeleteObject(bmp); DeleteDC(mem); EndPaint(hwnd,&ps); return 0;
 }
 if(msg==WM_DESTROY){PostQuitMessage(0);return 0;} return DefWindowProcA(hwnd,msg,wp,lp);
}
int WINAPI WinMain(HINSTANCE hi,HINSTANCE,LPSTR,int){WNDCLASSA wc{};wc.lpfnWndProc=WndProc;wc.hInstance=hi;wc.hCursor=LoadCursorA(nullptr,IDC_ARROW);wc.lpszClassName="InfinityMobiusEye";RegisterClassA(&wc);HWND hw=CreateWindowA(wc.lpszClassName,"TorusTap Unified 3D Lab: Infinity Mobius + Twin-Well (Z-/Z) + Center Eye Splice",WS_OVERLAPPEDWINDOW|WS_VISIBLE,140,85,940,620,nullptr,nullptr,hi,nullptr);SetTimer(hw,1,25,nullptr);MSG m;while(GetMessageA(&m,nullptr,0,0)){TranslateMessage(&m);DispatchMessage(&m);}return 0;}
