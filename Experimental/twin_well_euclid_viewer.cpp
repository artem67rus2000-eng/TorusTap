#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>
static float g_xI=0.24f, g_vI=0.0f, g_slope=0.72f, g_depthL=0.75f, g_depthR=0.78f, g_time=0.0f, g_scan=-1.0f;
static bool g_auto=true, g_pulse=true, g_drag=false;
float dual_well_y(float x){ float u=std::clamp(std::fabs(x),0.0f,1.0f); return -4.0f*((x<0.0f)?g_depthL:g_depthR)*u*(1.0f-u); }
float current_slope(){ return g_slope*(0.24f/std::max(0.08f,g_xI)); }
float secant_y(float x){ return -current_slope()*(x-g_xI); }
bool solve_wedge_roots(float& xe, float& xy){ float a=4.0f*g_depthR, k=current_slope(), b=k-a, c=-k*g_xI, d=b*b-4.0f*a*c; if(d<0.0f||a<1e-5f){xe=g_xI;xy=0.85f;return false;} float sq=std::sqrt(d); xe=std::clamp((-b-sq)/(2.0f*a),0.0f,1.0f); xy=std::clamp((-b+sq)/(2.0f*a),0.0f,1.0f); return true; }
POINT to_scr(float x,float y,int cx,int cy,float sx,float sy){ return {cx+(int)(x*sx), cy-(int)(y*sy)}; }
void draw_dot(HDC h,POINT p,int r,COLORREF c){ HBRUSH b=CreateSolidBrush(c); HPEN pn=CreatePen(PS_SOLID,1,RGB(255,255,255)); HGDIOBJ ob=SelectObject(h,b),op=SelectObject(h,pn); Ellipse(h,p.x-r,p.y-r,p.x+r,p.y+r); SelectObject(h,ob); SelectObject(h,op); DeleteObject(b); DeleteObject(pn); }
LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==WM_LBUTTONDOWN){g_drag=true;g_pulse=false;SetCapture(hwnd);return 0;}
 if(msg==WM_LBUTTONUP){g_drag=false;ReleaseCapture();return 0;}
 if(msg==WM_MOUSEMOVE&&g_drag){RECT rc;GetClientRect(hwnd,&rc);float ny=(float)((rc.bottom/2-15)-HIWORD(lp))/(rc.bottom*0.36f);g_depthR=std::clamp(std::fabs(ny)*1.15f,0.25f,1.15f);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
 if(msg==WM_MOUSEWHEEL){g_pulse=false;g_depthR=std::clamp(g_depthR+((short)HIWORD(wp)>0?0.06f:-0.06f),0.25f,1.15f);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
 if(msg==WM_KEYDOWN){if(wp==VK_SPACE)g_auto=!g_auto;if(wp=='P')g_pulse=!g_pulse;if(wp==VK_ESCAPE)DestroyWindow(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
 if(msg==WM_TIMER){float dt=0.025f;g_time+=dt;if(g_pulse)g_depthR=0.78f+0.30f*std::sin(g_time*1.6f);if(g_auto){g_scan+=0.015f;if(g_scan>1.0f)g_scan=-1.0f;}float f=-0.85f*(g_depthR-g_depthL)+0.35f*dual_well_y(g_scan)*g_scan;g_vI+=(f-3.2f*g_vI)*dt;g_xI+=g_vI*dt;if(g_xI<0.08f){g_xI=0.08f;g_vI=std::fabs(g_vI)*0.4f;}if(g_xI>0.72f){g_xI=0.72f;g_vI=-std::fabs(g_vI)*0.4f;}InvalidateRect(hwnd,nullptr,FALSE);return 0;}
 if(msg==WM_PAINT){PAINTSTRUCT ps;HDC hdc=BeginPaint(hwnd,&ps);RECT rc;GetClientRect(hwnd,&rc);HDC mem=CreateCompatibleDC(hdc);HBITMAP bmp=CreateCompatibleBitmap(hdc,rc.right,rc.bottom);SelectObject(mem,bmp);HBRUSH bg=CreateSolidBrush(RGB(15,18,23));FillRect(mem,&rc,bg);DeleteObject(bg);
  int cx=rc.right/2,cy=rc.bottom/2-15;float sx=rc.right*0.38f,sy=rc.bottom*0.36f;
  float xEnt=0,xY=0,area=0;bool hw=solve_wedge_roots(xEnt,xY);
  if(hw&&xY>xEnt+0.01f){std::vector<POINT> poly;int M=48;for(int i=0;i<=M;++i){float xx=xEnt+(xY-xEnt)*(float)i/M;float ya=dual_well_y(xx),ys=secant_y(xx);if(ys>ya)area+=(ys-ya)*((xY-xEnt)/M);poly.push_back(to_scr(xx,ya,cx,cy,sx,sy));}poly.push_back(to_scr(xY,secant_y(xY),cx,cy,sx,sy));poly.push_back(to_scr(xEnt,secant_y(xEnt),cx,cy,sx,sy));HBRUSH bw=CreateSolidBrush(RGB(32,74,88));HPEN pw=CreatePen(PS_SOLID,1,RGB(65,165,195));SelectObject(mem,bw);SelectObject(mem,pw);Polygon(mem,poly.data(),(int)poly.size());DeleteObject(bw);DeleteObject(pw);}
  HPEN pa=CreatePen(PS_SOLID,2,RGB(140,155,175));SelectObject(mem,pa);MoveToEx(mem,30,cy,nullptr);LineTo(mem,rc.right-30,cy);MoveToEx(mem,cx,65,nullptr);LineTo(mem,cx,rc.bottom-25);DeleteObject(pa);
  HPEN pt=CreatePen(PS_SOLID,4,RGB(115,65,145));SelectObject(mem,pt);POINT sl=to_scr(0.08f,0,cx,cy,sx,sy),sr=to_scr(0.72f,0,cx,cy,sx,sy);MoveToEx(mem,sl.x,sl.y,nullptr);LineTo(mem,sr.x,sr.y);DeleteObject(pt);
  HPEN pL=CreatePen(PS_SOLID,3,RGB(255,130,65)),pR=CreatePen(PS_SOLID,3,RGB(65,205,255));int N=160;
  SelectObject(mem,pL);for(int i=0;i<N;++i){float x0=-1.0f+(float)i/N,x1=-1.0f+(float)(i+1)/N;POINT p0=to_scr(x0,dual_well_y(x0),cx,cy,sx,sy),p1=to_scr(x1,dual_well_y(x1),cx,cy,sx,sy);MoveToEx(mem,p0.x,p0.y,nullptr);LineTo(mem,p1.x,p1.y);}
  SelectObject(mem,pR);for(int i=0;i<N;++i){float x0=(float)i/N,x1=(float)(i+1)/N;POINT p0=to_scr(x0,dual_well_y(x0),cx,cy,sx,sy),p1=to_scr(x1,dual_well_y(x1),cx,cy,sx,sy);MoveToEx(mem,p0.x,p0.y,nullptr);LineTo(mem,p1.x,p1.y);}
  DeleteObject(pL);DeleteObject(pR);
  HPEN ps2=CreatePen(PS_SOLID,2,RGB(240,215,90));SelectObject(mem,ps2);POINT s0=to_scr(-0.42f,secant_y(-0.42f),cx,cy,sx,sy),s1=to_scr(1.05f,secant_y(1.05f),cx,cy,sx,sy);MoveToEx(mem,s0.x,s0.y,nullptr);LineTo(mem,s1.x,s1.y);DeleteObject(ps2);
  float yY=dual_well_y(xY);POINT pI=to_scr(g_xI,0,cx,cy,sx,sy),pY=to_scr(xY,yY,cx,cy,sx,sy),pSig=to_scr(g_scan,dual_well_y(g_scan),cx,cy,sx,sy);
  HPEN ppy=CreatePen(PS_DOT,1,RGB(90,245,165));SelectObject(mem,ppy);MoveToEx(mem,pY.x,pY.y,nullptr);LineTo(mem,pY.x,cy);MoveToEx(mem,pY.x,pY.y,nullptr);LineTo(mem,cx,pY.y);DeleteObject(ppy);
  draw_dot(mem,pSig,6,(g_scan<0)?RGB(255,145,75):RGB(80,225,255));draw_dot(mem,to_scr(0,0,cx,cy,sx,sy),5,RGB(255,255,255));draw_dot(mem,pI,7,RGB(230,110,255));draw_dot(mem,pY,7,RGB(90,250,160));
  SetBkMode(mem,TRANSPARENT);HFONT f=CreateFontA(14,0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,"Consolas");SelectObject(mem,f);
  auto lbl=[&](float x,float y,int dx,int dy,const char* t,COLORREF c){POINT q=to_scr(x,y,cx,cy,sx,sy);SetTextColor(mem,c);TextOutA(mem,q.x+dx,q.y+dy,t,(int)strlen(t));};
  lbl(0,0,-20,-22,"R (0,0)",RGB(240,245,255));lbl(g_xI,0,8,-22,"I (Pivot)",RGB(235,135,255));lbl(xY,yY,10,-4,"Y (Slope Lock)",RGB(95,255,165));
  lbl(-0.5f,-g_depthL,-16,8,"Z-",RGB(255,145,85));lbl(0.5f,-g_depthR,-16,8,"Z",RGB(95,215,255));
  if(hw)lbl(0.5f*(xEnt+xY),0.55f*dual_well_y(0.5f*(xEnt+xY)),-36,-6,"Wedge (I-Z-Y)",RGB(130,230,255));
  char h1[150],h2[150];std::snprintf(h1,150,"Wedge (I-Z-Y): Pivot I(x=%.3f,0) <-> Slope Y(x=%.3f, y=%+.3f) | Area=%.3f",g_xI,xY,yY,area);
  std::snprintf(h2,150,"Depth Z=%.2f | P: Auto-Pulse | Wheel/Drag: Change Z | Space: Pause",g_depthR);
  SetTextColor(mem,RGB(110,255,175));TextOutA(mem,14,10,h1,(int)strlen(h1));SetTextColor(mem,RGB(235,175,255));TextOutA(mem,14,30,h2,(int)strlen(h2));
  BitBlt(hdc,0,0,rc.right,rc.bottom,mem,0,0,SRCCOPY);DeleteObject(f);DeleteObject(bmp);DeleteDC(mem);EndPaint(hwnd,&ps);return 0;}
 if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}return DefWindowProcA(hwnd,msg,wp,lp);}
int WINAPI WinMain(HINSTANCE hi,HINSTANCE,LPSTR,int){WNDCLASSA wc{};wc.lpfnWndProc=WndProc;wc.hInstance=hi;wc.hCursor=LoadCursorA(nullptr,IDC_ARROW);wc.lpszClassName="WedgeIZY";RegisterClassA(&wc);HWND hw=CreateWindowA(wc.lpszClassName,"TorusTap Active Wedge (I-Z-Y) & Intersection Y",WS_OVERLAPPEDWINDOW|WS_VISIBLE,150,90,940,620,nullptr,nullptr,hi,nullptr);SetTimer(hw,1,25,nullptr);MSG m;while(GetMessageA(&m,nullptr,0,0)){TranslateMessage(&m);DispatchMessage(&m);}return 0;}
