#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <algorithm>
struct V3{float x,y,z;};
static float yaw=0.35f,pitch=0.48f,eye=0.62f,ph=0.0f,roll=0.0f,vRoll=0.0f;
static bool drag=false,run=true,edge=false;
static POINT lp{};
POINT pj(V3 p,int cx,int cy,float s){float x1=p.x*cosf(yaw)-p.y*sinf(yaw),y1=p.x*sinf(yaw)+p.y*cosf(yaw),y2=y1*cosf(pitch)-p.z*sinf(pitch),z2=y1*sinf(pitch)+p.z*cosf(pitch),d=480.0f/(480.0f+y2);return{cx+(int)(x1*s*d),cy-(int)(z2*s*d)};}
V3 pt(float t,float s,float sd){float d=t-3.14159265f;while(d>3.14159265f)d-=6.2831853f;while(d<-3.14159265f)d+=6.2831853f;float u=d/0.45f,ev=(std::fabs(u)<1.0f)?(eye*cosf(1.570796f*u)):0.0f;float wb=edge?6.0f:36.0f,cx=155.0f*sinf(t),cy=78.0f*sinf(2*t),wz=-42.0f*sinf(2*t),ls=s+sd*ev,tw=edge?1.570796f:(0.5f*t),nx=-sinf(t)*0.35f,ny=cosf(t),ln=std::hypot(nx,ny),w=wb*ls;return{cx+w*cosf(tw)*(nx/ln),cy+w*cosf(tw)*(ny/ln),wz+w*sinf(tw)};}
LRESULT CALLBACK WP(HWND hw,UINT m,WPARAM w,LPARAM l){
 if(m==WM_LBUTTONDOWN){drag=true;lp={(short)LOWORD(l),(short)HIWORD(l)};SetCapture(hw);return 0;}
 if(m==WM_LBUTTONUP){drag=false;ReleaseCapture();return 0;}
 if(m==WM_MOUSEMOVE&&drag){POINT c{(short)LOWORD(l),(short)HIWORD(l)};yaw+=(c.x-lp.x)*0.01f;pitch=std::clamp(pitch+(c.y-lp.y)*0.01f,-1.45f,1.45f);lp=c;InvalidateRect(hw,0,0);return 0;}
 if(m==WM_MOUSEWHEEL){eye=std::clamp(eye+((short)HIWORD(w)>0?0.05f:-0.05f),0.0f,0.95f);InvalidateRect(hw,0,0);return 0;}
 if(m==WM_KEYDOWN){if(w==VK_SPACE)run=!run;if(w=='E')edge=!edge;if(w==VK_ESCAPE)DestroyWindow(hw);InvalidateRect(hw,0,0);return 0;}
 if(m==WM_TIMER){if(run){ph+=0.025f;float waveTorque=0.45f*sinf(ph*1.5f);float keelRestore=-14.0f*roll-4.2f*vRoll;vRoll+=(waveTorque+keelRestore)*0.025f;roll+=vRoll*0.025f;}InvalidateRect(hw,0,0);return 0;}
 if(m==WM_PAINT){PAINTSTRUCT ps;HDC h=BeginPaint(hw,&ps);RECT r;GetClientRect(hw,&r);HDC mm=CreateCompatibleDC(h);HBITMAP bm=CreateCompatibleBitmap(h,r.right,r.bottom);SelectObject(mm,bm);HBRUSH bg=CreateSolidBrush(RGB(14,16,22));FillRect(mm,&r,bg);DeleteObject(bg);
  int cx=r.right/2,cy=r.bottom/2+20;float sc=1.08f;HPEN pg=CreatePen(PS_SOLID,1,RGB(50,95,130));SelectObject(mm,pg);
  for(int i=0;i<150;++i){float t=6.2831853f*i/150;POINT a=pj(pt(t,1,0.35f),cx,cy,sc),b=pj(pt(t,-1,-0.35f),cx,cy,sc);MoveToEx(mm,a.x,a.y,0);LineTo(mm,b.x,b.y);}DeleteObject(pg);
  for(int rim=0;rim<2;++rim){float rs=(rim==0)?1.0f:-1.0f;HPEN pr=CreatePen(PS_SOLID,3,RGB(255,140,55));SelectObject(mm,pr);for(int i=0;i<140;++i){float t0=6.2831853f*i/140,t1=6.2831853f*(i+1)/140;POINT q0=pj(pt(t0,rs,rs*0.35f),cx,cy,sc),q1=pj(pt(t1,rs,rs*0.35f),cx,cy,sc);MoveToEx(mm,q0.x,q0.y,0);LineTo(mm,q1.x,q1.y);}POINT rd=pj(pt(ph*1.3f+rim*3.14159f,rs,rs*0.35f),cx,cy,sc);HBRUSH br=CreateSolidBrush(RGB(255,110,45));SelectObject(mm,br);Ellipse(mm,rd.x-6,rd.y-6,rd.x+6,rd.y+6);DeleteObject(br);DeleteObject(pr);}COLORREF cl[4]={RGB(255,95,120),RGB(85,245,165),RGB(85,205,255),RGB(235,135,255)};float ps2[4]={-0.75f,-0.25f,0.25f,0.75f};
  for(int k=0;k<4;++k){HPEN pl=CreatePen(PS_SOLID,2,cl[k]);SelectObject(mm,pl);float sd=(ps2[k]>=0)?0.45f:-0.45f;for(int i=0;i<140;++i){float t0=6.2831853f*i/140,t1=6.2831853f*(i+1)/140;POINT q0=pj(pt(t0,ps2[k],sd),cx,cy,sc),q1=pj(pt(t1,ps2[k],sd),cx,cy,sc);MoveToEx(mm,q0.x,q0.y,0);LineTo(mm,q1.x,q1.y);}POINT dt=pj(pt(ph+k*0.4f,ps2[k],sd),cx,cy,sc);HBRUSH br=CreateSolidBrush(cl[k]);SelectObject(mm,br);Ellipse(mm,dt.x-5,dt.y-5,dt.x+5,dt.y+5);DeleteObject(br);DeleteObject(pl);}
  SetBkMode(mm,TRANSPARENT);SetTextColor(mm,RGB(130,235,255));char tx[100];std::snprintf(tx,100,"4-Lane Mobius | Mode: %s [Press E] | Wheel: Eye | Drag: 3D",edge?"C+ EDGE (Zero-Lag)":"C- PLANE (4 Lanes)");TextOutA(mm,14,12,tx,(int)strlen(tx));
  SetTextColor(mm,RGB(245,220,95));const char* f2="Formula: R(t)=[A*sin(t), B*sin(2t), -Z*sin(2t)] + W(edge)*[s + side*Eye(t)]*N(twist)";TextOutA(mm,14,32,f2,(int)strlen(f2));SetTextColor(mm,RGB(115,245,175));const char* f3="Bottom Keel Rims: Active Roll Stabilizer | Inner Lanes (+) | Outer Rims (-) [Press E]";TextOutA(mm,14,50,f3,(int)strlen(f3));BitBlt(h,0,0,r.right,r.bottom,mm,0,0,SRCCOPY);DeleteObject(bm);DeleteDC(mm);EndPaint(hw,&ps);return 0;}
 if(m==WM_DESTROY){PostQuitMessage(0);return 0;}return DefWindowProcA(hw,m,w,l);}
int WINAPI WinMain(HINSTANCE hi,HINSTANCE,LPSTR,int){WNDCLASSA wc{};wc.lpfnWndProc=WP;wc.hInstance=hi;wc.hCursor=LoadCursorA(0,IDC_ARROW);wc.lpszClassName="M4L";RegisterClassA(&wc);HWND hw=CreateWindowA("M4L","TorusTap 4-Lane Mobius & C+ Edge Bypass",WS_OVERLAPPEDWINDOW|WS_VISIBLE,150,90,920,580,0,0,hi,0);SetTimer(hw,1,25,0);MSG m;while(GetMessageA(&m,0,0,0)){TranslateMessage(&m);DispatchMessage(&m);}return 0;}




