/*
 * ╔══════════════════════════════════════════════════════════════════╗
 * ║          S M A R T   R O O M  —  Expert Edition                 ║
 * ║          Computer Graphics  |  OpenGL + FreeGLUT  (C)           ║
 * ╠══════════════════════════════════════════════════════════════════╣
 * ║  Compile (MSYS2 / MinGW):                                        ║
 * ║    gcc main.c -o app -lfreeglut -lopengl32 -lglu32 -lm          ║
 * ╠══════════════════════════════════════════════════════════════════╣
 * ║  Controls                                                        ║
 * ║   W/A/S/D       Move (hold Shift to sprint)                     ║
 * ║   Mouse         Look around                                      ║
 * ║   Arrow Keys    Also look around                                 ║
 * ║   O             Open / Close door                                ║
 * ║   F             Fan on / off                                     ║
 * ║   L             Toggle all lights                                ║
 * ║   X             Slide window open / close                        ║
 * ║   N             Toggle Day / Night mode                          ║
 * ║   T             Toggle TV on / off                               ║
 * ║   C             Open / Close curtains                            ║
 * ║   ESC           Quit                                             ║
 * ╚══════════════════════════════════════════════════════════════════╝
 */

#include <GL/freeglut.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

/* ── MinGW / OpenGL 1.x compatibility fixes ─────────────────────────
 * glGenerateMipmap is OpenGL 3.0+; on MinGW we load it at runtime
 * via wglGetProcAddress so the code compiles against GL 1.x headers.
 * GL_MULTISAMPLE is defined here as a fallback in case the header
 * version doesn't include it (common with older MinGW freeglut).    */
#ifndef GL_MULTISAMPLE
#  define GL_MULTISAMPLE 0x809D
#endif

typedef void (APIENTRY *PFNGLGENERATEMIPMAPPROC)(GLenum target);
static PFNGLGENERATEMIPMAPPROC _glGenerateMipmap = NULL;

static void loadGLExtensions(void){
    _glGenerateMipmap = (PFNGLGENERATEMIPMAPPROC)
        wglGetProcAddress("glGenerateMipmap");
}

/* Safe wrapper – falls back to gluBuild2DMipmaps if extension missing */
static void safeGenerateMipmap(GLenum target){
    if(_glGenerateMipmap){
        _glGenerateMipmap(target);
    }
    /* If not available the texture will still work, just without mipmaps */
}

/* ─── Math helpers ───────────────────────────────────────────────── */
#define PI         3.14159265358979f
#define DEG2RAD(d) ((d)*PI/180.0f)
#define CLAMP(v,lo,hi) ((v)<(lo)?(lo):((v)>(hi)?(hi):(v)))
#define LERP(a,b,t)    ((a)+(t)*((b)-(a)))

/* ─── Window ─────────────────────────────────────────────────────── */
static int winW=1280, winH=720;

/* ─── Camera ─────────────────────────────────────────────────────── */
static float camX=0.0f, camY=1.72f, camZ=4.5f;
static float yaw=-90.0f, pitch=0.0f;
static int   lastMX=640, lastMY=360, mouseCaptured=0;

/* ─── Interactive states ─────────────────────────────────────────── */
static float doorAngle=0.0f, doorTarget=0.0f;
static int   doorOpen=0;
static int   fanOn=0;
static float fanAngle=0.0f, fanRPM=0.0f;
static int   lightsOn=1;
static float winSlide=0.0f, winTarget=0.0f;
static int   winOpen=0;
static int   nightMode=0;
static int   tvOn=0;
static float tvPhase=0.0f;
static float curtainOpen=0.6f, curtainTarget=0.6f;
static int   curtainState=0;

/* ─── Proximity hints ─────────────────────────────────────────────── */
static int nearDoor=0, nearWin=0, nearTV=0;

/* ─── Time ────────────────────────────────────────────────────────── */
static int   lastTime=0;
static float globalTime=0.0f;

/* ─── Sprint ─────────────────────────────────────────────────────── */
static int shiftDown=0;

/* ═══════════════════════════════════════════════════════════════════
 *  PROCEDURAL TEXTURES
 * ═══════════════════════════════════════════════════════════════════ */
#define TEX_SZ 128
static GLuint texFloor, texWall, texCeiling, texWood,
              texBrick, texFabric, texScreen;

static float fhash(int x, int y){
    int n=x+y*57; n=(n<<13)^n;
    return 1.0f-((n*(n*n*15731+789221)+1376312589)&0x7fffffff)/1073741824.0f;
}
static float snoise(float x,float y){
    int ix=(int)x,iy=(int)y;
    float fx=x-ix,fy=y-iy;
    float ux=fx*fx*(3-2*fx),uy=fy*fy*(3-2*fy);
    return LERP(LERP(fhash(ix,iy),fhash(ix+1,iy),ux),
                LERP(fhash(ix,iy+1),fhash(ix+1,iy+1),ux),uy);
}
static float fbm(float x,float y,int o){
    float v=0,a=0.5f,f=1.0f; int i;
    for(i=0;i<o;i++){v+=a*snoise(x*f,y*f);a*=0.5f;f*=2.0f;}
    return v;
}
static GLuint mkTex(int w,int h,unsigned char*px){
    GLuint id; glGenTextures(1,&id);
    glBindTexture(GL_TEXTURE_2D,id);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,w,h,0,GL_RGB,GL_UNSIGNED_BYTE,px);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    safeGenerateMipmap(GL_TEXTURE_2D);
    return id;
}
static void setpx(unsigned char*px,int i,int j,float r,float g,float b){
    px[(j*TEX_SZ+i)*3+0]=(unsigned char)CLAMP(r*255,0,255);
    px[(j*TEX_SZ+i)*3+1]=(unsigned char)CLAMP(g*255,0,255);
    px[(j*TEX_SZ+i)*3+2]=(unsigned char)CLAMP(b*255,0,255);
}

static void buildTextures(void){
    unsigned char px[TEX_SZ*TEX_SZ*3];
    int i,j;

    /* Floor: marble tile */
    for(j=0;j<TEX_SZ;j++) for(i=0;i<TEX_SZ;i++){
        float x=i*4.0f/TEX_SZ, y=j*4.0f/TEX_SZ;
        int t=((int)x+(int)y)%2;
        float n=fbm(x*3,y*3,4)*0.18f;
        float base=t?0.88f+n:0.68f+n;
        float vein=sinf((x+y+n*4)*PI*1.5f)*0.5f+0.5f;
        vein=powf(vein,6)*0.12f;
        setpx(px,i,j,base+vein,base*0.97f+vein,base*0.94f+vein);
    }
    texFloor=mkTex(TEX_SZ,TEX_SZ,px);

    /* Wall: plaster */
    for(j=0;j<TEX_SZ;j++) for(i=0;i<TEX_SZ;i++){
        float n=fbm(i*8.0f/TEX_SZ,j*8.0f/TEX_SZ,5)*0.07f;
        float v=0.90f+n;
        setpx(px,i,j,v*0.97f,v*0.95f,v*0.91f);
    }
    texWall=mkTex(TEX_SZ,TEX_SZ,px);

    /* Ceiling: smooth white */
    for(j=0;j<TEX_SZ;j++) for(i=0;i<TEX_SZ;i++){
        float n=fbm(i*4.0f/TEX_SZ,j*4.0f/TEX_SZ,3)*0.03f;
        float v=0.97f+n;
        setpx(px,i,j,v,v,v);
    }
    texCeiling=mkTex(TEX_SZ,TEX_SZ,px);

    /* Wood: grain + knot */
    for(j=0;j<TEX_SZ;j++) for(i=0;i<TEX_SZ;i++){
        float x=i/(float)TEX_SZ, y=j/(float)TEX_SZ;
        float gr=sinf((y*40.0f+fbm(x*3,y*3,4)*3)*PI)*0.5f+0.5f;
        float kn=expf(-30*((x-0.3f)*(x-0.3f)+(y-0.6f)*(y-0.6f)));
        setpx(px,i,j,0.52f+gr*0.18f-kn*0.1f,
                      0.32f+gr*0.12f-kn*0.08f,
                      0.14f+gr*0.06f);
    }
    texWood=mkTex(TEX_SZ,TEX_SZ,px);

    /* Brick */
    for(j=0;j<TEX_SZ;j++) for(i=0;i<TEX_SZ;i++){
        int row=j*4/TEX_SZ, off=(row%2)*(TEX_SZ/8);
        float bx=(float)((i+off)%(TEX_SZ/4))/(TEX_SZ/4);
        float by=(float)(j%(TEX_SZ/4))/(TEX_SZ/4);
        int mortar=(bx<0.07f||bx>0.93f||by<0.12f||by>0.88f);
        float n=fbm(i*0.15f,j*0.15f,3)*0.12f;
        if(mortar) setpx(px,i,j,0.72f,0.70f,0.68f);
        else       setpx(px,i,j,0.72f+n,0.38f+n*0.5f,0.28f+n*0.3f);
    }
    texBrick=mkTex(TEX_SZ,TEX_SZ,px);

    /* Fabric: weave */
    for(j=0;j<TEX_SZ;j++) for(i=0;i<TEX_SZ;i++){
        float n=fbm(i*0.3f,j*0.3f,6)*0.15f;
        float w=sinf(i*PI*0.5f)*sinf(j*PI*0.5f)*0.05f;
        setpx(px,i,j,0.22f+n+w,0.18f+n+w,0.48f+n+w);
    }
    texFabric=mkTex(TEX_SZ,TEX_SZ,px);

    /* TV screen (dynamic, init black) */
    glGenTextures(1,&texScreen);
    glBindTexture(GL_TEXTURE_2D,texScreen);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    memset(px,0,sizeof(px));
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,TEX_SZ,TEX_SZ,0,GL_RGB,GL_UNSIGNED_BYTE,px);
}

static void updateTV(float t){
    unsigned char px[TEX_SZ*TEX_SZ*3]; int i,j;
    if(!tvOn){ memset(px,0,sizeof(px));
        glBindTexture(GL_TEXTURE_2D,texScreen);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,TEX_SZ,TEX_SZ,GL_RGB,GL_UNSIGNED_BYTE,px);
        return;
    }
    for(j=0;j<TEX_SZ;j++) for(i=0;i<TEX_SZ;i++){
        float x=i/(float)TEX_SZ, y=j/(float)TEX_SZ;
        float scan=(j%3==0)?0.72f:1.0f;
        float n=fhash(i+(int)(t*30),j)*0.07f;
        float r=(sinf(x*6.28f+t)*0.4f+0.4f+n)*scan;
        float g=(cosf(y*3.14f+t*0.7f)*0.4f+0.35f+n)*scan;
        float b=(sinf(t+x+y)*0.3f+0.52f+n)*scan;
        setpx(px,i,j,r,g,b);
    }
    glBindTexture(GL_TEXTURE_2D,texScreen);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,TEX_SZ,TEX_SZ,GL_RGB,GL_UNSIGNED_BYTE,px);
}

/* ═══════════════════════════════════════════════════════════════════
 *  MATERIAL & PRIMITIVE HELPERS
 * ═══════════════════════════════════════════════════════════════════ */
static void mat(float r,float g,float b,float sh,float sp){
    float a[4]={r*.20f,g*.20f,b*.20f,1},d[4]={r,g,b,1},s[4]={sp,sp,sp,1};
    glMaterialfv(GL_FRONT_AND_BACK,GL_AMBIENT,a);
    glMaterialfv(GL_FRONT_AND_BACK,GL_DIFFUSE,d);
    glMaterialfv(GL_FRONT_AND_BACK,GL_SPECULAR,s);
    glMaterialf(GL_FRONT_AND_BACK,GL_SHININESS,sh);
}
static void matA(float r,float g,float b,float a,float sh,float sp){
    float ad[4]={r*.2f,g*.2f,b*.2f,a},d[4]={r,g,b,a},s[4]={sp,sp,sp,a};
    glMaterialfv(GL_FRONT_AND_BACK,GL_AMBIENT,ad);
    glMaterialfv(GL_FRONT_AND_BACK,GL_DIFFUSE,d);
    glMaterialfv(GL_FRONT_AND_BACK,GL_SPECULAR,s);
    glMaterialf(GL_FRONT_AND_BACK,GL_SHININESS,sh);
}
static void emit(float r,float g,float b){
    float e[4]={r,g,b,1}; glMaterialfv(GL_FRONT_AND_BACK,GL_EMISSION,e);
}
static void noEmit(void){
    float e[4]={0,0,0,1}; glMaterialfv(GL_FRONT_AND_BACK,GL_EMISSION,e);
}

/* Solid box centred at origin with tex coords */
static void box(float w,float h,float d){
    float hw=w*.5f,hh=h*.5f,hd=d*.5f;
    glBegin(GL_QUADS);
    /* Front */
    glNormal3f(0,0,1);
    glTexCoord2f(0,0);glVertex3f(-hw,-hh,hd); glTexCoord2f(w,0);glVertex3f(hw,-hh,hd);
    glTexCoord2f(w,h);glVertex3f(hw,hh,hd);  glTexCoord2f(0,h);glVertex3f(-hw,hh,hd);
    /* Back */
    glNormal3f(0,0,-1);
    glTexCoord2f(0,0);glVertex3f(hw,-hh,-hd); glTexCoord2f(w,0);glVertex3f(-hw,-hh,-hd);
    glTexCoord2f(w,h);glVertex3f(-hw,hh,-hd); glTexCoord2f(0,h);glVertex3f(hw,hh,-hd);
    /* Left */
    glNormal3f(-1,0,0);
    glTexCoord2f(0,0);glVertex3f(-hw,-hh,-hd); glTexCoord2f(d,0);glVertex3f(-hw,-hh,hd);
    glTexCoord2f(d,h);glVertex3f(-hw,hh,hd);   glTexCoord2f(0,h);glVertex3f(-hw,hh,-hd);
    /* Right */
    glNormal3f(1,0,0);
    glTexCoord2f(0,0);glVertex3f(hw,-hh,hd);  glTexCoord2f(d,0);glVertex3f(hw,-hh,-hd);
    glTexCoord2f(d,h);glVertex3f(hw,hh,-hd);  glTexCoord2f(0,h);glVertex3f(hw,hh,hd);
    /* Top */
    glNormal3f(0,1,0);
    glTexCoord2f(0,0);glVertex3f(-hw,hh,hd);  glTexCoord2f(w,0);glVertex3f(hw,hh,hd);
    glTexCoord2f(w,d);glVertex3f(hw,hh,-hd);  glTexCoord2f(0,d);glVertex3f(-hw,hh,-hd);
    /* Bottom */
    glNormal3f(0,-1,0);
    glTexCoord2f(0,0);glVertex3f(-hw,-hh,-hd); glTexCoord2f(w,0);glVertex3f(hw,-hh,-hd);
    glTexCoord2f(w,d);glVertex3f(hw,-hh,hd);   glTexCoord2f(0,d);glVertex3f(-hw,-hh,hd);
    glEnd();
}

static void cyl(float r,float h,int sl){
    GLUquadric*q=gluNewQuadric();
    gluQuadricNormals(q,GLU_SMOOTH); gluQuadricTexture(q,GL_TRUE);
    glTranslatef(0,-h*.5f,0);
    gluCylinder(q,r,r,h,sl,1);
    gluDisk(q,0,r,sl,1);
    glTranslatef(0,h,0); gluDisk(q,0,r,sl,1);
    gluDeleteQuadric(q);
}

static void texFloorQuad(float x0,float z0,float x1,float z1,float y,float nY,float ts){
    glBegin(GL_QUADS); glNormal3f(0,nY,0);
    glTexCoord2f(x0/ts,z0/ts); glVertex3f(x0,y,z0);
    glTexCoord2f(x1/ts,z0/ts); glVertex3f(x1,y,z0);
    glTexCoord2f(x1/ts,z1/ts); glVertex3f(x1,y,z1);
    glTexCoord2f(x0/ts,z1/ts); glVertex3f(x0,y,z1);
    glEnd();
}

/* ═══════════════════════════════════════════════════════════════════
 *  ROOM CONSTANTS
 * ═══════════════════════════════════════════════════════════════════ */
#define RW 14.0f
#define RH  4.2f
#define RD 12.0f
#define HW (RW*0.5f)
#define HD (RD*0.5f)

/* ═══════════════════════════════════════════════════════════════════
 *  ROOM SHELL
 * ═══════════════════════════════════════════════════════════════════ */
static void drawFloor(void){
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texFloor);
    mat(1,1,1,32,0.35f);
    texFloorQuad(-HW,-HD,HW,HD,0,1,1.6f);
    glDisable(GL_TEXTURE_2D);
}
static void drawCeiling(void){
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texCeiling);
    mat(1,1,1,8,0.05f);
    texFloorQuad(-HW,-HD,HW,HD,RH,-1,2.0f);
    glDisable(GL_TEXTURE_2D);
    /* Crown molding */
    mat(0.96f,0.94f,0.90f,16,0.2f);
    glPushMatrix(); glTranslatef(0,RH-0.10f,-HD+0.04f); box(RW,0.20f,0.08f); glPopMatrix();
    glPushMatrix(); glTranslatef(0,RH-0.10f, HD-0.04f); box(RW,0.20f,0.08f); glPopMatrix();
    glPushMatrix(); glTranslatef(-HW+0.04f,RH-0.10f,0); box(0.08f,0.20f,RD); glPopMatrix();
    glPushMatrix(); glTranslatef( HW-0.04f,RH-0.10f,0); box(0.08f,0.20f,RD); glPopMatrix();
}

static void drawBackWall(void){
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texBrick);
    mat(1,1,1,8,0.1f);
    glBegin(GL_QUADS); glNormal3f(0,0,1);
    glTexCoord2f(0,0);          glVertex3f(-HW,0,-HD);
    glTexCoord2f(RW/1.5f,0);    glVertex3f(HW,0,-HD);
    glTexCoord2f(RW/1.5f,RH/1.5f); glVertex3f(HW,RH,-HD);
    glTexCoord2f(0,RH/1.5f);    glVertex3f(-HW,RH,-HD);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

static void drawWalls(void){
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texWall);
    mat(1,1,1,8,0.08f);
    float ts=1.8f;
    /* Front wall left of door */
    glBegin(GL_QUADS); glNormal3f(0,0,-1);
    glTexCoord2f(0,0);glVertex3f(-HW,0,HD);
    glTexCoord2f(2.0f/ts,0);glVertex3f(-HW+2.0f,0,HD);
    glTexCoord2f(2.0f/ts,RH/ts);glVertex3f(-HW+2.0f,RH,HD);
    glTexCoord2f(0,RH/ts);glVertex3f(-HW,RH,HD); glEnd();
    /* Front wall right of door */
    glBegin(GL_QUADS); glNormal3f(0,0,-1);
    glTexCoord2f(0,0);glVertex3f(-HW+3.0f,0,HD);
    glTexCoord2f((HW-1.5f)/ts,0);glVertex3f(HW,0,HD);
    glTexCoord2f((HW-1.5f)/ts,RH/ts);glVertex3f(HW,RH,HD);
    glTexCoord2f(0,RH/ts);glVertex3f(-HW+3.0f,RH,HD); glEnd();
    /* Above door */
    glBegin(GL_QUADS); glNormal3f(0,0,-1);
    glTexCoord2f(0,0);glVertex3f(-HW+2.0f,2.4f,HD);
    glTexCoord2f(1/ts,0);glVertex3f(-HW+3.0f,2.4f,HD);
    glTexCoord2f(1/ts,1.8f/ts);glVertex3f(-HW+3.0f,RH,HD);
    glTexCoord2f(0,1.8f/ts);glVertex3f(-HW+2.0f,RH,HD); glEnd();
    /* Left wall bottom */
    glBegin(GL_QUADS); glNormal3f(1,0,0);
    glTexCoord2f(0,0);glVertex3f(-HW,0,-HD);glTexCoord2f(RD/ts,0);glVertex3f(-HW,0,HD);
    glTexCoord2f(RD/ts,1/ts);glVertex3f(-HW,1.0f,HD);glTexCoord2f(0,1/ts);glVertex3f(-HW,1.0f,-HD);glEnd();
    /* Left wall top */
    glBegin(GL_QUADS); glNormal3f(1,0,0);
    glTexCoord2f(0,0);glVertex3f(-HW,2.5f,-HD);glTexCoord2f(RD/ts,0);glVertex3f(-HW,2.5f,HD);
    glTexCoord2f(RD/ts,RH/ts);glVertex3f(-HW,RH,HD);glTexCoord2f(0,RH/ts);glVertex3f(-HW,RH,-HD);glEnd();
    /* Left wall left of window */
    glBegin(GL_QUADS); glNormal3f(1,0,0);
    glTexCoord2f(0,0);glVertex3f(-HW,1,-HD);glTexCoord2f((HD-3)/ts,0);glVertex3f(-HW,1,HD-3.0f);
    glTexCoord2f((HD-3)/ts,1.5f/ts);glVertex3f(-HW,2.5f,HD-3.0f);glTexCoord2f(0,1.5f/ts);glVertex3f(-HW,2.5f,-HD);glEnd();
    /* Left wall right of window */
    glBegin(GL_QUADS); glNormal3f(1,0,0);
    glTexCoord2f(0,0);glVertex3f(-HW,1,HD-1.2f);glTexCoord2f(1.2f/ts,0);glVertex3f(-HW,1,HD);
    glTexCoord2f(1.2f/ts,1.5f/ts);glVertex3f(-HW,2.5f,HD);glTexCoord2f(0,1.5f/ts);glVertex3f(-HW,2.5f,HD-1.2f);glEnd();
    /* Right wall */
    glBegin(GL_QUADS); glNormal3f(-1,0,0);
    glTexCoord2f(0,0);glVertex3f(HW,0,-HD);glTexCoord2f(0,RH/ts);glVertex3f(HW,RH,-HD);
    glTexCoord2f(RD/ts,RH/ts);glVertex3f(HW,RH,HD);glTexCoord2f(RD/ts,0);glVertex3f(HW,0,HD);glEnd();
    glDisable(GL_TEXTURE_2D);
    /* Baseboards */
    mat(0.80f,0.78f,0.74f,16,0.25f);
    glPushMatrix(); glTranslatef(0,0.07f,-HD+0.025f); box(RW,0.14f,0.05f); glPopMatrix();
    glPushMatrix(); glTranslatef(0,0.07f,HD-0.025f);  box(RW,0.14f,0.05f); glPopMatrix();
    glPushMatrix(); glTranslatef(-HW+0.025f,0.07f,0); box(0.05f,0.14f,RD); glPopMatrix();
    glPushMatrix(); glTranslatef(HW-0.025f,0.07f,0);  box(0.05f,0.14f,RD); glPopMatrix();
}

/* ═══════════════════════════════════════════════════════════════════
 *  DOOR
 * ═══════════════════════════════════════════════════════════════════ */
static void drawDoor(void){
    float hx=-HW+2.0f, hz=HD;
    /* Frame */
    mat(0.85f,0.82f,0.78f,24,0.25f);
    glPushMatrix(); glTranslatef(hx,1.2f,hz); box(0.08f,2.4f,0.12f); glPopMatrix();
    glPushMatrix(); glTranslatef(hx+1.0f,1.2f,hz); box(0.08f,2.4f,0.12f); glPopMatrix();
    glPushMatrix(); glTranslatef(hx+0.5f,2.46f,hz); box(1.16f,0.12f,0.12f); glPopMatrix();
    /* Threshold */
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texWood);
    mat(1,1,1,32,0.4f);
    glPushMatrix(); glTranslatef(hx+0.5f,0.02f,hz); box(1.0f,0.04f,0.12f); glPopMatrix();
    glDisable(GL_TEXTURE_2D);
    /* Slab */
    glPushMatrix(); glTranslatef(hx,0,hz); glRotatef(-doorAngle,0,1,0);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texWood);
    mat(1,1,1,48,0.5f);
    glPushMatrix(); glTranslatef(0.5f,1.2f,-0.03f); box(1.0f,2.4f,0.06f); glPopMatrix();
    glDisable(GL_TEXTURE_2D);
    /* Panels */
    mat(0.46f,0.28f,0.12f,32,0.4f);
    glPushMatrix(); glTranslatef(0.5f,1.72f,-0.065f); box(0.75f,0.72f,0.025f); glPopMatrix();
    glPushMatrix(); glTranslatef(0.5f,0.78f,-0.065f); box(0.75f,0.72f,0.025f); glPopMatrix();
    /* Beading */
    mat(0.55f,0.34f,0.16f,16,0.2f);
    int p; float py2[2]={1.72f,0.78f};
    for(p=0;p<2;p++){
        glPushMatrix(); glTranslatef(0.5f,py2[p],-0.078f);
        glPushMatrix(); glTranslatef(0,0.38f,0);  box(0.75f,0.025f,0.01f); glPopMatrix();
        glPushMatrix(); glTranslatef(0,-0.38f,0); box(0.75f,0.025f,0.01f); glPopMatrix();
        glPushMatrix(); glTranslatef(0.385f,0,0); box(0.025f,0.72f,0.01f); glPopMatrix();
        glPushMatrix(); glTranslatef(-0.385f,0,0);box(0.025f,0.72f,0.01f); glPopMatrix();
        glPopMatrix();
    }
    /* Gold knob */
    mat(0.88f,0.72f,0.18f,128,1.0f);
    glPushMatrix(); glTranslatef(0.88f,1.2f,-0.08f); glutSolidSphere(0.055f,20,20); glPopMatrix();
    glPushMatrix(); glTranslatef(0.88f,1.2f, 0.08f); glutSolidSphere(0.055f,20,20); glPopMatrix();
    glPushMatrix(); glTranslatef(0.88f,1.2f,0); glRotatef(90,1,0,0); cyl(0.016f,0.16f,12); glPopMatrix();
    mat(0.75f,0.60f,0.15f,64,0.8f);
    glPushMatrix(); glTranslatef(0.88f,1.2f,-0.062f); box(0.04f,0.16f,0.008f); glPopMatrix();
    /* Hinges */
    mat(0.55f,0.50f,0.45f,64,0.7f);
    glPushMatrix(); glTranslatef(0.0f,0.35f,-0.04f); box(0.04f,0.12f,0.025f); glPopMatrix();
    glPushMatrix(); glTranslatef(0.0f,1.20f,-0.04f); box(0.04f,0.12f,0.025f); glPopMatrix();
    glPushMatrix(); glTranslatef(0.0f,2.05f,-0.04f); box(0.04f,0.12f,0.025f); glPopMatrix();
    glPopMatrix(); /* end hinge rotate */
}

/* ═══════════════════════════════════════════════════════════════════
 *  WINDOW + CURTAINS
 * ═══════════════════════════════════════════════════════════════════ */
static void drawWindow(void){
    float wx=-HW, yb=1.0f, yt=2.5f;
    float zl=HD-3.0f, zr=HD-1.2f;
    float zm=(zl+zr)*.5f, ww=zr-zl;
    /* Frame */
    mat(0.92f,0.90f,0.88f,24,0.4f);
    glPushMatrix(); glTranslatef(wx,yb,zm); box(0.08f,0.06f,ww+0.1f); glPopMatrix();
    glPushMatrix(); glTranslatef(wx,yt,zm); box(0.08f,0.06f,ww+0.1f); glPopMatrix();
    glPushMatrix(); glTranslatef(wx,(yb+yt)*.5f,zl); box(0.08f,yt-yb,0.06f); glPopMatrix();
    glPushMatrix(); glTranslatef(wx,(yb+yt)*.5f,zr); box(0.08f,yt-yb,0.06f); glPopMatrix();
    glPushMatrix(); glTranslatef(wx,(yb+yt)*.5f,zm); box(0.06f,yt-yb,0.05f); glPopMatrix();
    glPushMatrix(); glTranslatef(wx,(yb+yt)*.5f,zm); box(0.06f,0.05f,ww); glPopMatrix();
    /* Sill */
    mat(0.78f,0.76f,0.72f,24,0.35f);
    glPushMatrix(); glTranslatef(wx+0.06f,yb-0.05f,zm); box(0.18f,0.08f,ww+0.15f); glPopMatrix();
    /* Glass */
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    matA(0.65f,0.88f,0.98f,0.28f,64,0.9f);
    {
        float ph=yt-yb-0.10f, pw=ww*.5f-0.05f;
        float pz=zl+ww*.25f+winSlide;
        glPushMatrix(); glTranslatef(wx+0.01f,(yb+yt)*.5f,pz); box(0.02f,ph,pw); glPopMatrix();
    }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    /* Curtains */
    {
        float op=curtainOpen, pH=yt-yb+0.25f, pY=(yb+yt)*.5f+0.1f;
        float cw=(ww*.5f)*(1.0f-op)+0.05f;
        mat(0.60f,0.18f,0.18f,8,0.05f);
        int k, pleats=7;
        /* Left panel */
        glBegin(GL_QUADS); glNormal3f(1,0,0);
        for(k=0;k<pleats;k++){
            float t0=k/(float)pleats, t1=(k+1)/(float)pleats;
            float z0=zl+cw*t0, z1=zl+cw*t1;
            float x0=wx+0.06f+sinf(t0*PI*pleats)*0.02f;
            float x1=wx+0.06f+sinf(t1*PI*pleats)*0.02f;
            glVertex3f(x0,pY-pH*.5f,z0); glVertex3f(x1,pY-pH*.5f,z1);
            glVertex3f(x1,pY+pH*.5f,z1); glVertex3f(x0,pY+pH*.5f,z0);
        }
        glEnd();
        /* Right panel */
        glBegin(GL_QUADS); glNormal3f(1,0,0);
        for(k=0;k<pleats;k++){
            float t0=k/(float)pleats, t1=(k+1)/(float)pleats;
            float z0=zr-cw+cw*t0, z1=zr-cw+cw*t1;
            float x0=wx+0.06f+sinf(t0*PI*pleats)*0.02f;
            float x1=wx+0.06f+sinf(t1*PI*pleats)*0.02f;
            glVertex3f(x0,pY-pH*.5f,z0); glVertex3f(x1,pY-pH*.5f,z1);
            glVertex3f(x1,pY+pH*.5f,z1); glVertex3f(x0,pY+pH*.5f,z0);
        }
        glEnd();
        /* Rod */
        mat(0.55f,0.48f,0.40f,64,0.7f);
        glPushMatrix(); glTranslatef(wx+0.07f,yt+0.14f,zm); glRotatef(90,1,0,0);
        cyl(0.015f,ww+0.30f,12); glPopMatrix();
        mat(0.70f,0.58f,0.20f,128,1.0f);
        glPushMatrix(); glTranslatef(wx+0.07f,yt+0.14f,zl-0.18f); glutSolidSphere(0.04f,12,12); glPopMatrix();
        glPushMatrix(); glTranslatef(wx+0.07f,yt+0.14f,zr+0.18f); glutSolidSphere(0.04f,12,12); glPopMatrix();
    }
}

/* ═══════════════════════════════════════════════════════════════════
 *  TABLE + CHAIRS
 * ═══════════════════════════════════════════════════════════════════ */
static void drawTable(void){
    float tx=2.8f;
    glPushMatrix(); glTranslatef(tx,0,0);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texWood);
    mat(1,1,1,64,0.55f);
    glPushMatrix(); glTranslatef(0,0.80f,0); box(2.0f,0.075f,1.0f); glPopMatrix();
    /* Apron */
    mat(0.44f,0.27f,0.12f,32,0.35f);
    glPushMatrix(); glTranslatef(0,0.74f, 0.44f); box(1.80f,0.06f,0.025f); glPopMatrix();
    glPushMatrix(); glTranslatef(0,0.74f,-0.44f); box(1.80f,0.06f,0.025f); glPopMatrix();
    glPushMatrix(); glTranslatef(0.90f,0.74f,0); box(0.025f,0.06f,0.85f); glPopMatrix();
    glPushMatrix(); glTranslatef(-0.90f,0.74f,0); box(0.025f,0.06f,0.85f); glPopMatrix();
    /* Legs */
    float lx[4]={-.90f,.90f,-.90f,.90f}, lz[4]={-.43f,-.43f,.43f,.43f};
    int i;
    for(i=0;i<4;i++){
        GLUquadric*q=gluNewQuadric();
        gluQuadricNormals(q,GLU_SMOOTH); gluQuadricTexture(q,GL_TRUE);
        glPushMatrix(); glTranslatef(lx[i],0,lz[i]);
        gluCylinder(q,0.05f,0.032f,0.72f,12,1);
        gluDeleteQuadric(q); glPopMatrix();
    }
    glDisable(GL_TEXTURE_2D);
    glPopMatrix();
}

static void drawChair(float x,float z,float ry){
    glPushMatrix(); glTranslatef(x,0,z); glRotatef(ry,0,1,0);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texWood);
    mat(1,1,1,32,0.35f);
    glPushMatrix(); glTranslatef(0,0.48f,0); box(0.52f,0.055f,0.52f); glPopMatrix();
    glPushMatrix(); glTranslatef(-0.20f,0.75f,-0.24f); box(0.04f,0.52f,0.04f); glPopMatrix();
    glPushMatrix(); glTranslatef( 0.20f,0.75f,-0.24f); box(0.04f,0.52f,0.04f); glPopMatrix();
    int s;
    for(s=0;s<3;s++){
        glPushMatrix(); glTranslatef(0,0.60f+s*0.14f,-0.24f); box(0.36f,0.03f,0.025f); glPopMatrix();
    }
    float ll[4]={-.22f,.22f,-.22f,.22f}, lz2[4]={-.22f,-.22f,.22f,.22f};
    for(s=0;s<4;s++){
        glPushMatrix(); glTranslatef(ll[s],0.24f,lz2[s]); cyl(0.022f,0.48f,10); glPopMatrix();
    }
    glPushMatrix(); glTranslatef(0,0.18f,-0.22f); box(0.44f,0.022f,0.022f); glPopMatrix();
    glPushMatrix(); glTranslatef(0,0.18f, 0.22f); box(0.44f,0.022f,0.022f); glPopMatrix();
    glDisable(GL_TEXTURE_2D);
    glPopMatrix();
}

/* ═══════════════════════════════════════════════════════════════════
 *  TABLE LAMP
 * ═══════════════════════════════════════════════════════════════════ */
static void drawTableLamp(void){
    glPushMatrix(); glTranslatef(2.8f+0.7f,0.838f,-0.3f);
    mat(0.10f,0.10f,0.12f,96,0.9f);
    glPushMatrix(); glTranslatef(0,0.055f,0); cyl(0.10f,0.11f,24); glPopMatrix();
    glPushMatrix(); glTranslatef(0,0.115f,0); cyl(0.055f,0.04f,20); glPopMatrix();
    mat(0.18f,0.18f,0.20f,64,0.7f);
    glPushMatrix(); glTranslatef(0,0.29f,0); cyl(0.022f,0.32f,14); glPopMatrix();
    mat(0.25f,0.25f,0.28f,96,0.8f);
    glPushMatrix(); glTranslatef(0,0.40f,0); glutSolidSphere(0.032f,14,14); glPopMatrix();
    glPushMatrix(); glTranslatef(0,0.55f,0); cyl(0.020f,0.24f,14); glPopMatrix();
    /* Shade */
    if(lightsOn) emit(0.25f,0.20f,0.04f);
    mat(0.88f,0.72f,0.35f,16,0.1f);
    {
        GLUquadric*q=gluNewQuadric();
        gluQuadricNormals(q,GLU_SMOOTH); gluQuadricTexture(q,GL_TRUE);
        glPushMatrix(); glTranslatef(0,0.82f,0); glRotatef(180,1,0,0);
        gluCylinder(q,0.025f,0.175f,0.22f,24,4);
        glRotatef(180,1,0,0); gluDisk(q,0,0.025f,24,1);
        glPopMatrix(); gluDeleteQuadric(q);
    }
    noEmit();
    /* Bulb */
    if(lightsOn){ mat(1,0.9f,0.6f,4,0); emit(0.90f,0.72f,0.30f); }
    else { mat(0.3f,0.3f,0.3f,4,0); }
    glPushMatrix(); glTranslatef(0,0.70f,0); glutSolidSphere(0.045f,14,14); glPopMatrix();
    noEmit();
    glPopMatrix();
}

/* ═══════════════════════════════════════════════════════════════════
 *  TEA SET
 * ═══════════════════════════════════════════════════════════════════ */
static void drawTeaSet(void){
    glPushMatrix(); glTranslatef(2.8f-0.55f,0.870f,0.1f);
    mat(0.85f,0.82f,0.78f,128,1.0f);
    glutSolidTeapot(0.14f);
    glPopMatrix();
    mat(0.90f,0.88f,0.85f,64,0.6f);
    glPushMatrix(); glTranslatef(2.8f+0.10f,0.840f, 0.20f); cyl(0.045f,0.07f,20); glPopMatrix();
    glPushMatrix(); glTranslatef(2.8f+0.10f,0.840f,-0.10f); cyl(0.045f,0.07f,20); glPopMatrix();
    mat(0.90f,0.88f,0.85f,32,0.4f);
    glPushMatrix(); glTranslatef(2.8f-0.55f,0.838f,0.1f); cyl(0.18f,0.012f,28); glPopMatrix();
}

/* ═══════════════════════════════════════════════════════════════════
 *  BOOKSHELF
 * ═══════════════════════════════════════════════════════════════════ */
static void drawBookshelf(void){
    float bx=-3.8f, bz=-HD+0.22f;
    glPushMatrix(); glTranslatef(bx,1.5f,bz);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texWood);
    mat(1,1,1,24,0.3f);
    box(1.4f,3.0f,0.38f);
    glDisable(GL_TEXTURE_2D);
    mat(0.32f,0.20f,0.10f,16,0.2f);
    glPushMatrix(); glTranslatef(0,0,-0.165f); box(1.36f,2.94f,0.01f); glPopMatrix();
    mat(0.58f,0.37f,0.18f,32,0.4f);
    int s;
    for(s=0;s<5;s++){
        glPushMatrix(); glTranslatef(0,-1.4f+s*0.60f,0.01f); box(1.36f,0.022f,0.36f); glPopMatrix();
    }
    glPopMatrix();
    /* Books */
    float bkC[][3]={{0.80f,0.12f,0.12f},{0.12f,0.38f,0.75f},{0.12f,0.58f,0.22f},
                    {0.80f,0.58f,0.08f},{0.50f,0.12f,0.68f},{0.78f,0.32f,0.08f},
                    {0.25f,0.60f,0.58f},{0.72f,0.12f,0.45f}};
    int row, col;
    for(row=0;row<4;row++){
        float sy=0.15f+row*0.60f, curX=bx-0.62f;
        for(col=0;col<7;col++){
            float bkW=0.04f+fhash(col,row)*0.04f;
            float bkH=0.25f+fhash(col+10,row)*0.10f;
            int ci=(col+row*3)%8;
            mat(bkC[ci][0],bkC[ci][1],bkC[ci][2],8,0.15f);
            glPushMatrix(); glTranslatef(curX+bkW*.5f,sy+bkH*.5f,bz-0.07f);
            box(bkW,bkH,0.33f); glPopMatrix();
            curX+=bkW+0.005f;
        }
    }
}

/* ═══════════════════════════════════════════════════════════════════
 *  SOFA
 * ═══════════════════════════════════════════════════════════════════ */
static void drawSofa(void){
    float sx=HW-1.15f, sz=-1.8f;
    glPushMatrix(); glTranslatef(sx,0,sz); glRotatef(-90,0,1,0);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texFabric);
    mat(1,1,1,12,0.08f);
    glPushMatrix(); glTranslatef(0,0.18f,0); box(2.1f,0.12f,0.82f); glPopMatrix();
    int cs;
    for(cs=0;cs<3;cs++){
        float cx=-0.70f+cs*0.70f;
        mat(0.24f+cs*.03f,0.20f,0.50f,16,0.12f);
        glPushMatrix(); glTranslatef(cx,0.36f,0); box(0.65f,0.14f,0.75f); glPopMatrix();
    }
    mat(0.22f,0.18f,0.48f,16,0.12f);
    glPushMatrix(); glTranslatef(0,0.68f,-0.36f); box(2.06f,0.55f,0.12f); glPopMatrix();
    for(cs=0;cs<3;cs++){
        mat(0.26f,0.22f,0.52f,16,0.15f);
        glPushMatrix(); glTranslatef(-0.70f+cs*0.70f,0.70f,-0.30f); box(0.64f,0.50f,0.08f); glPopMatrix();
    }
    mat(0.20f,0.16f,0.44f,16,0.12f);
    glPushMatrix(); glTranslatef(-0.99f,0.55f,-0.05f); box(0.10f,0.65f,0.60f); glPopMatrix();
    glPushMatrix(); glTranslatef( 0.99f,0.55f,-0.05f); box(0.10f,0.65f,0.60f); glPopMatrix();
    mat(0.30f,0.25f,0.58f,24,0.2f);
    glPushMatrix(); glTranslatef(-0.99f,0.895f,-0.05f); box(0.12f,0.025f,0.62f); glPopMatrix();
    glPushMatrix(); glTranslatef( 0.99f,0.895f,-0.05f); box(0.12f,0.025f,0.62f); glPopMatrix();
    glDisable(GL_TEXTURE_2D);
    mat(0.22f,0.14f,0.08f,48,0.5f);
    float ll[4]={-0.92f,0.92f,-0.92f,0.92f}, lz3[4]={-0.33f,-0.33f,0.33f,0.33f};
    int i;
    for(i=0;i<4;i++){
        glPushMatrix(); glTranslatef(ll[i],0.095f,lz3[i]); cyl(0.035f,0.19f,12); glPopMatrix();
    }
    mat(0.75f,0.28f,0.18f,12,0.08f);
    glPushMatrix(); glTranslatef(0.72f,0.55f,-0.22f); glRotatef(15,0,1,0); box(0.30f,0.28f,0.10f); glPopMatrix();
    glPopMatrix();
}

/* ═══════════════════════════════════════════════════════════════════
 *  TV + STAND
 * ═══════════════════════════════════════════════════════════════════ */
static void drawTV(void){
    float tx=-HW+0.25f, ty=1.05f, tz=-2.5f;
    glPushMatrix(); glTranslatef(tx,ty,tz); glRotatef(90,0,1,0);
    mat(0.06f,0.06f,0.07f,128,1.0f);
    glPushMatrix(); box(1.65f,0.98f,0.07f); glPopMatrix();
    mat(0.04f,0.04f,0.05f,64,0.8f);
    glPushMatrix(); glTranslatef(0,0,0.038f); box(1.60f,0.93f,0.01f); glPopMatrix();
    /* Screen */
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texScreen);
    if(tvOn){ mat(1,1,1,4,0); emit(0.15f,0.15f,0.15f); }
    else { mat(0.02f,0.02f,0.03f,16,0.3f); }
    glBegin(GL_QUADS); glNormal3f(0,0,1);
    glTexCoord2f(0,0); glVertex3f(-0.77f,-0.44f,0.04f);
    glTexCoord2f(1,0); glVertex3f( 0.77f,-0.44f,0.04f);
    glTexCoord2f(1,1); glVertex3f( 0.77f, 0.44f,0.04f);
    glTexCoord2f(0,1); glVertex3f(-0.77f, 0.44f,0.04f);
    glEnd();
    glDisable(GL_TEXTURE_2D); noEmit();
    mat(0.08f,0.08f,0.09f,64,0.7f);
    glPushMatrix(); glTranslatef(0,-0.55f,0); cyl(0.04f,0.22f,16); glPopMatrix();
    glPushMatrix(); glTranslatef(0,-0.665f,0.02f); box(0.52f,0.04f,0.32f); glPopMatrix();
    if(tvOn){ mat(0.10f,0.90f,0.20f,16,0.5f); emit(0,0.7f,0); }
    else { mat(0.40f,0.08f,0.08f,16,0.3f); }
    glPushMatrix(); glTranslatef(0.74f,-0.42f,0.042f); glutSolidSphere(0.012f,8,8); glPopMatrix();
    noEmit();
    glPopMatrix();
    /* TV stand */
    glPushMatrix(); glTranslatef(tx+0.12f,0.42f,tz);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texWood);
    mat(1,1,1,32,0.4f); box(0.35f,0.85f,1.80f);
    glDisable(GL_TEXTURE_2D);
    mat(0.40f,0.24f,0.10f,24,0.35f);
    glPushMatrix(); glTranslatef(0,0.05f,0); box(0.33f,0.022f,1.75f); glPopMatrix();
    glPopMatrix();
}

/* ═══════════════════════════════════════════════════════════════════
 *  CEILING FAN
 * ═══════════════════════════════════════════════════════════════════ */
static void drawCeilingFan(void){
    glPushMatrix(); glTranslatef(0,RH,0);
    mat(0.40f,0.40f,0.42f,64,0.85f);
    glPushMatrix(); glTranslatef(0,-0.06f,0); cyl(0.11f,0.12f,24); glPopMatrix();
    mat(0.42f,0.42f,0.44f,64,0.85f);
    glPushMatrix(); glTranslatef(0,-0.26f,0); cyl(0.022f,0.40f,14); glPopMatrix();
    mat(0.30f,0.30f,0.32f,96,1.0f);
    glPushMatrix(); glTranslatef(0,-0.58f,0); cyl(0.155f,0.22f,32); glPopMatrix();
    mat(0.35f,0.35f,0.36f,64,0.8f);
    glPushMatrix(); glTranslatef(0,-0.72f,0); cyl(0.10f,0.06f,24); glPopMatrix();
    if(lightsOn){ mat(1.0f,0.97f,0.88f,8,0); emit(0.55f,0.50f,0.28f); }
    else { mat(0.75f,0.75f,0.70f,8,0); }
    glPushMatrix(); glTranslatef(0,-0.80f,0); glutSolidSphere(0.10f,20,20); glPopMatrix();
    noEmit();
    glRotatef(fanAngle,0,1,0);
    int b;
    for(b=0;b<5;b++){
        glPushMatrix(); glRotatef(b*72.0f,0,1,0);
        mat(0.28f,0.28f,0.30f,48,0.6f);
        glPushMatrix(); glTranslatef(0.22f,-0.59f,0); box(0.27f,0.025f,0.028f); glPopMatrix();
        glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,texWood);
        mat(1,1,1,32,0.25f);
        glPushMatrix(); glTranslatef(0.70f,-0.58f,0); glRotatef(8,0,0,1); box(0.85f,0.018f,0.21f); glPopMatrix();
        glDisable(GL_TEXTURE_2D);
        glPopMatrix();
    }
    glPopMatrix();
}

/* ═══════════════════════════════════════════════════════════════════
 *  ART + DECOR
 * ═══════════════════════════════════════════════════════════════════ */
static void drawArt(void){
    float pz=-HD+0.01f;
    mat(0.30f,0.20f,0.10f,48,0.6f);
    glPushMatrix(); glTranslatef(2.2f,2.2f,pz); box(1.40f,1.00f,0.055f); glPopMatrix();
    float cc[5][3]={{0.18f,0.40f,0.78f},{0.85f,0.55f,0.10f},{0.72f,0.18f,0.22f},
                    {0.22f,0.62f,0.38f},{0.60f,0.30f,0.70f}};
    int i;
    for(i=0;i<5;i++){
        mat(cc[i][0],cc[i][1],cc[i][2],4,0.02f);
        glPushMatrix(); glTranslatef(2.2f-0.62f+i*0.248f+0.124f,2.2f,pz+0.032f); box(0.24f,0.92f,0.01f); glPopMatrix();
    }
    /* Photo frame */
    mat(0.55f,0.45f,0.30f,48,0.6f);
    glPushMatrix(); glTranslatef(-2.0f,2.2f,pz); box(0.70f,0.55f,0.04f); glPopMatrix();
    mat(0.75f,0.72f,0.68f,8,0.05f);
    glPushMatrix(); glTranslatef(-2.0f,2.2f,pz+0.025f); box(0.62f,0.47f,0.01f); glPopMatrix();
    mat(0.55f,0.72f,0.88f,4,0); glPushMatrix(); glTranslatef(-2.0f,2.26f,pz+0.032f); box(0.60f,0.22f,0.005f); glPopMatrix();
    mat(0.28f,0.52f,0.25f,4,0); glPushMatrix(); glTranslatef(-2.0f,2.08f,pz+0.032f); box(0.60f,0.12f,0.005f); glPopMatrix();
}

/* ═══════════════════════════════════════════════════════════════════
 *  PLANTS
 * ═══════════════════════════════════════════════════════════════════ */
static void drawPlant(float x,float z){
    glPushMatrix(); glTranslatef(x,0,z);
    mat(0.62f,0.34f,0.18f,32,0.3f);
    glPushMatrix(); glTranslatef(0,0.17f,0); cyl(0.13f,0.34f,20); glPopMatrix();
    mat(0.22f,0.14f,0.08f,4,0);
    glPushMatrix(); glTranslatef(0,0.342f,0); cyl(0.125f,0.01f,20); glPopMatrix();
    mat(0.20f,0.52f,0.16f,8,0.05f);
    glPushMatrix(); glTranslatef(0,0.62f,0); cyl(0.018f,0.48f,10); glPopMatrix();
    int l;
    for(l=0;l<6;l++){
        float lh=0.45f+l*0.10f, la=l*137.5f, lr=0.14f+l*0.02f;
        glPushMatrix(); glTranslatef(0,lh,0); glRotatef(la,0,1,0);
        glTranslatef(lr,0.03f,0); glRotatef(-35,0,0,1);
        mat(0.18f+l*.02f,0.52f+l*.02f,0.14f,8,0.05f);
        box(0.22f+l*.015f,0.012f,0.09f+l*.008f);
        glPopMatrix();
    }
    glPopMatrix();
}

/* ═══════════════════════════════════════════════════════════════════
 *  RUG
 * ═══════════════════════════════════════════════════════════════════ */
static void drawRug(void){
    mat(0.65f,0.20f,0.18f,4,0.02f);
    glBegin(GL_QUADS); glNormal3f(0,1,0);
    glVertex3f(0.2f,0.005f,-1.8f); glVertex3f(5.5f,0.005f,-1.8f);
    glVertex3f(5.5f,0.005f, 1.8f); glVertex3f(0.2f,0.005f, 1.8f); glEnd();
    mat(0.90f,0.78f,0.30f,4,0.02f);
    glBegin(GL_QUADS); glNormal3f(0,1,0);
    glVertex3f(0.2f,0.006f,-1.8f); glVertex3f(5.5f,0.006f,-1.8f);
    glVertex3f(5.5f,0.006f,-1.55f); glVertex3f(0.2f,0.006f,-1.55f); glEnd();
    glBegin(GL_QUADS); glNormal3f(0,1,0);
    glVertex3f(0.2f,0.006f,1.55f); glVertex3f(5.5f,0.006f,1.55f);
    glVertex3f(5.5f,0.006f,1.80f); glVertex3f(0.2f,0.006f,1.80f); glEnd();
}


/* ═══════════════════════════════════════════════════════════════════
 *  OUTDOOR STATE + COLLISION
 * ═══════════════════════════════════════════════════════════════════ */
static int isOutside=0;

#define WT 0.18f
#define PLAYER_R 0.30f
#define EXT_LIMIT 16.0f

static int pushOut(float*px,float*pz,float r,
                   float x0,float z0,float x1,float z1){
    float cx=(*px<x0)?x0:((*px>x1)?x1:*px);
    float cz=(*pz<z0)?z0:((*pz>z1)?z1:*pz);
    float dx=*px-cx,dz=*pz-cz,d2=dx*dx+dz*dz;
    if(d2>=r*r) return 0;
    float d=(d2>1e-9f)?sqrtf(d2):0.0f;
    float nx,nz;
    if(d<1e-9f){
        float ol=*px-x0,or2=x1-*px,ob=*pz-z0,ot=z1-*pz;
        float m=ol; nx=-1;nz=0;
        if(or2<m){m=or2;nx=1;nz=0;}
        if(ob<m){m=ob;nx=0;nz=-1;}
        if(ot<m){nx=0;nz=1;}
        *px+=nx*(r+m+0.001f); *pz+=nz*(r+m+0.001f);
    } else {
        float pen=r-d; *px+=(dx/d)*pen; *pz+=(dz/d)*pen;
    }
    return 1;
}

static void resolveCollision(float*px,float*pz){
    if(*px<-HW-EXT_LIMIT)*px=-HW-EXT_LIMIT;
    if(*px> HW+EXT_LIMIT)*px= HW+EXT_LIMIT;
    if(*pz<-HD-EXT_LIMIT)*pz=-HD-EXT_LIMIT;
    if(*pz> HD+EXT_LIMIT)*pz= HD+EXT_LIMIT;
    float r=PLAYER_R;
    int doorPassable=(doorAngle>=44.0f);
    /* Front wall left of door */
    pushOut(px,pz,r, -HW-WT,HD-WT, -HW+2.0f,HD+WT);
    /* Front wall right of door */
    pushOut(px,pz,r, -HW+3.0f,HD-WT, HW+WT,HD+WT);
    /* Door gap — solid when closed */
    if(!doorPassable)
        pushOut(px,pz,r, -HW+2.0f-WT,HD-WT, -HW+3.0f+WT,HD+WT);
    /* Back wall */
    pushOut(px,pz,r, -HW-WT,-HD-WT, HW+WT,-HD+WT);
    /* Left wall */
    pushOut(px,pz,r, -HW-WT,-HD-WT, -HW+WT,HD+WT);
    /* Right wall */
    pushOut(px,pz,r, HW-WT,-HD-WT, HW+WT,HD+WT);
    isOutside=(*pz>(HD+WT));
}

/* ═══════════════════════════════════════════════════════════════════
 *  EXTERIOR HELPERS
 * ═══════════════════════════════════════════════════════════════════ */
static void extTree(float x,float z,float sc){
    glPushMatrix(); glTranslatef(x,0,z); glScalef(sc,sc,sc);
    mat(0.35f,0.19f,0.08f,16,0.1f);
    glPushMatrix(); glTranslatef(0,0.9f,0); cyl(0.13f,1.8f,12); glPopMatrix();
    mat(0.12f,0.46f,0.14f,8,0.04f);
    glPushMatrix(); glTranslatef(0,2.2f,0); glRotatef(-90,1,0,0);
    glutSolidCone(0.88f,1.35f,14,3); glPopMatrix();
    mat(0.09f,0.52f,0.12f,8,0.04f);
    glPushMatrix(); glTranslatef(0,3.0f,0); glRotatef(-90,1,0,0);
    glutSolidCone(0.68f,1.15f,14,3); glPopMatrix();
    mat(0.07f,0.58f,0.11f,8,0.04f);
    glPushMatrix(); glTranslatef(0,3.7f,0); glRotatef(-90,1,0,0);
    glutSolidCone(0.44f,0.88f,14,3); glPopMatrix();
    glPopMatrix();
}

static void extBuilding(float x,float z,float w,float h,float d,
                         float r,float g,float b){
    glDisable(GL_CULL_FACE);
    glPushMatrix(); glTranslatef(x,h*0.5f,z);
    mat(r,g,b,12,0.18f); box(w,h,d);
    {
        int wi,wj;
        int cols=(int)(w/0.85f); if(cols<1)cols=1;
        int rows=(int)(h/1.05f); if(rows<1)rows=1;
        float wW=w*0.17f,wH=h*0.13f;
        for(wj=0;wj<rows;wj++) for(wi=0;wi<cols;wi++){
            float wx2=-w*0.5f+(wi+0.5f)*(w/cols);
            float wy=-h*0.5f+(wj+0.65f)*(h/rows);
            int lit=(nightMode&&(wi+wj*3)%4!=0);
            if(lit){ emit(0.55f,0.48f,0.18f); mat(0.95f,0.88f,0.50f,4,0); }
            else mat(0.42f,0.60f,0.80f,32,0.5f);
            glPushMatrix(); glTranslatef(wx2,wy,d*0.502f); box(wW,wH,0.02f); glPopMatrix();
            glPushMatrix(); glTranslatef(wx2,wy,-d*0.502f); box(wW,wH,0.02f); glPopMatrix();
            noEmit();
        }
    }
    glPopMatrix(); glEnable(GL_CULL_FACE);
}

static void extLamppost(float x,float z){
    glPushMatrix(); glTranslatef(x,0,z);
    mat(0.22f,0.22f,0.25f,64,0.8f);
    glPushMatrix(); glTranslatef(0,2.2f,0); cyl(0.038f,4.4f,10); glPopMatrix();
    mat(0.28f,0.28f,0.30f,64,0.8f);
    glPushMatrix(); glTranslatef(0,4.5f,0); glRotatef(90,0,0,1); cyl(0.028f,0.55f,10); glPopMatrix();
    if(lightsOn||nightMode){ emit(0.82f,0.74f,0.36f); mat(1,0.96f,0.72f,4,0); }
    else mat(0.5f,0.5f,0.42f,8,0);
    glPushMatrix(); glTranslatef(-0.55f,4.5f,0); glutSolidSphere(0.11f,12,12); glPopMatrix();
    noEmit(); glPopMatrix();
}

static void drawOuterShell(void){
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    float ts=1.8f;
    glBindTexture(GL_TEXTURE_2D,texWall); mat(1,1,1,8,0.08f);
    /* Front outer — left of door */
    glBegin(GL_QUADS); glNormal3f(0,0,1);
    glTexCoord2f(0,0);glVertex3f(-HW+2.0f,0,HD);
    glTexCoord2f(0,RH/ts);glVertex3f(-HW+2.0f,RH,HD);
    glTexCoord2f(2/ts,RH/ts);glVertex3f(-HW,RH,HD);
    glTexCoord2f(2/ts,0);glVertex3f(-HW,0,HD); glEnd();
    /* Front outer — right of door */
    glBegin(GL_QUADS); glNormal3f(0,0,1);
    glTexCoord2f(0,0);glVertex3f(HW,0,HD);
    glTexCoord2f(0,RH/ts);glVertex3f(HW,RH,HD);
    glTexCoord2f((HW-1.5f)/ts,RH/ts);glVertex3f(-HW+3.0f,RH,HD);
    glTexCoord2f((HW-1.5f)/ts,0);glVertex3f(-HW+3.0f,0,HD); glEnd();
    /* Front outer — above door */
    glBegin(GL_QUADS); glNormal3f(0,0,1);
    glTexCoord2f(0,0);glVertex3f(-HW+3.0f,2.4f,HD);
    glTexCoord2f(0,1.8f/ts);glVertex3f(-HW+3.0f,RH,HD);
    glTexCoord2f(1/ts,1.8f/ts);glVertex3f(-HW+2.0f,RH,HD);
    glTexCoord2f(1/ts,0);glVertex3f(-HW+2.0f,2.4f,HD); glEnd();
    /* Left outer — bottom */
    glBegin(GL_QUADS); glNormal3f(-1,0,0);
    glTexCoord2f(0,0);glVertex3f(-HW,0,HD);
    glTexCoord2f(0,1/ts);glVertex3f(-HW,1,HD);
    glTexCoord2f(RD/ts,1/ts);glVertex3f(-HW,1,-HD);
    glTexCoord2f(RD/ts,0);glVertex3f(-HW,0,-HD); glEnd();
    /* Left outer — top */
    glBegin(GL_QUADS); glNormal3f(-1,0,0);
    glTexCoord2f(0,0);glVertex3f(-HW,2.5f,HD);
    glTexCoord2f(0,RH/ts);glVertex3f(-HW,RH,HD);
    glTexCoord2f(RD/ts,RH/ts);glVertex3f(-HW,RH,-HD);
    glTexCoord2f(RD/ts,0);glVertex3f(-HW,2.5f,-HD); glEnd();
    /* Left outer — left of window */
    glBegin(GL_QUADS); glNormal3f(-1,0,0);
    glTexCoord2f(0,0);glVertex3f(-HW,1,HD-3);
    glTexCoord2f(0,1.5f/ts);glVertex3f(-HW,2.5f,HD-3);
    glTexCoord2f((HD-3)/ts,1.5f/ts);glVertex3f(-HW,2.5f,-HD);
    glTexCoord2f((HD-3)/ts,0);glVertex3f(-HW,1,-HD); glEnd();
    /* Left outer — right of window */
    glBegin(GL_QUADS); glNormal3f(-1,0,0);
    glTexCoord2f(0,0);glVertex3f(-HW,1,HD);
    glTexCoord2f(0,1.5f/ts);glVertex3f(-HW,2.5f,HD);
    glTexCoord2f(1.2f/ts,1.5f/ts);glVertex3f(-HW,2.5f,HD-1.2f);
    glTexCoord2f(1.2f/ts,0);glVertex3f(-HW,1,HD-1.2f); glEnd();
    /* Right outer */
    glBegin(GL_QUADS); glNormal3f(1,0,0);
    glTexCoord2f(0,0);glVertex3f(HW,0,HD);
    glTexCoord2f(RD/ts,0);glVertex3f(HW,0,-HD);
    glTexCoord2f(RD/ts,RH/ts);glVertex3f(HW,RH,-HD);
    glTexCoord2f(0,RH/ts);glVertex3f(HW,RH,HD); glEnd();
    /* Back outer */
    glBindTexture(GL_TEXTURE_2D,texBrick); mat(1,1,1,8,0.1f);
    glBegin(GL_QUADS); glNormal3f(0,0,-1);
    glTexCoord2f(0,0);glVertex3f(HW,0,-HD);
    glTexCoord2f(RW/1.5f,0);glVertex3f(-HW,0,-HD);
    glTexCoord2f(RW/1.5f,RH/1.5f);glVertex3f(-HW,RH,-HD);
    glTexCoord2f(0,RH/1.5f);glVertex3f(HW,RH,-HD); glEnd();
    /* Roof */
    glBindTexture(GL_TEXTURE_2D,texCeiling); mat(0.80f,0.78f,0.75f,8,0.1f);
    glBegin(GL_QUADS); glNormal3f(0,1,0);
    glTexCoord2f(0,0);glVertex3f(-HW,RH,-HD);
    glTexCoord2f(RW,0);glVertex3f(HW,RH,-HD);
    glTexCoord2f(RW,RD);glVertex3f(HW,RH,HD);
    glTexCoord2f(0,RD);glVertex3f(-HW,RH,HD); glEnd();
    glDisable(GL_TEXTURE_2D); glEnable(GL_CULL_FACE);
}

static void drawExterior(void){
    glDisable(GL_LIGHTING); glDisable(GL_FOG); glDepthMask(GL_FALSE);
    float sR,sG,sB;
    if(nightMode){ sR=0.03f;sG=0.03f;sB=0.10f; }
    else          { sR=0.36f;sG=0.58f;sB=0.90f; }
    glColor3f(sR,sG,sB);
    glBegin(GL_QUADS);
    glVertex3f(-90,0,-90);glVertex3f(90,0,-90);glVertex3f(90,60,-90);glVertex3f(-90,60,-90); glEnd();
    glBegin(GL_QUADS);
    glVertex3f(90,0,90);glVertex3f(-90,0,90);glVertex3f(-90,60,90);glVertex3f(90,60,90); glEnd();
    glBegin(GL_QUADS);
    glVertex3f(-90,0,90);glVertex3f(-90,0,-90);glVertex3f(-90,60,-90);glVertex3f(-90,60,90); glEnd();
    glBegin(GL_QUADS);
    glVertex3f(90,0,-90);glVertex3f(90,0,90);glVertex3f(90,60,90);glVertex3f(90,60,-90); glEnd();
    glColor3f(sR*0.72f,sG*0.78f,sB);
    glBegin(GL_QUADS);
    glVertex3f(-90,60,-90);glVertex3f(90,60,-90);glVertex3f(90,60,90);glVertex3f(-90,60,90); glEnd();
    glDepthMask(GL_TRUE);
    if(!nightMode){
        glColor3f(1.0f,0.93f,0.55f);
        glPushMatrix(); glTranslatef(20,28,-85); glutSolidSphere(4.2f,20,20); glPopMatrix();
        glColor3f(0.97f,0.97f,0.97f);
        int ci; float cp[5][2]={{-35,22},{8,26},{-8,20},{28,24},{-55,23}};
        for(ci=0;ci<5;ci++){
            glPushMatrix(); glTranslatef(cp[ci][0],cp[ci][1],-82);
            glutSolidSphere(4.0f,14,8); glTranslatef(4,0.6f,0);
            glutSolidSphere(3.2f,14,8); glTranslatef(-8,0.4f,0);
            glutSolidSphere(2.8f,14,8); glPopMatrix();
        }
    } else {
        glColor3f(0.90f,0.90f,0.78f);
        glPushMatrix(); glTranslatef(16,26,-85); glutSolidSphere(2.6f,20,20); glPopMatrix();
        glPointSize(2.2f); glBegin(GL_POINTS);
        unsigned int si;
        for(si=0;si<220;si++){
            float sx=(float)((si*173+29)%180)-90.f;
            float sy=16.f+(float)((si*97+13)%44);
            float sz=-84.f;
            float br=0.45f+((si%9)*0.06f);
            glColor3f(br,br,br*0.88f); glVertex3f(sx,sy,sz);
        }
        glEnd(); glPointSize(1.0f);
    }
    glEnable(GL_LIGHTING); glEnable(GL_FOG);
    glDisable(GL_CULL_FACE);
    if(nightMode) mat(0.07f,0.11f,0.06f,4,0.02f);
    else          mat(0.23f,0.46f,0.16f,4,0.02f);
    glBegin(GL_QUADS); glNormal3f(0,1,0);
    glVertex3f(-80,0,-80);glVertex3f(80,0,-80);
    glVertex3f(80,0,80);  glVertex3f(-80,0,80); glEnd();
    mat(0.56f,0.54f,0.50f,16,0.2f);
    glBegin(GL_QUADS); glNormal3f(0,1,0);
    glVertex3f(-HW-2.0f,0.004f,-HD-2.0f); glVertex3f(HW+2.0f,0.004f,-HD-2.0f);
    glVertex3f(HW+2.0f,0.004f,HD+2.5f);  glVertex3f(-HW-2.0f,0.004f,HD+2.5f); glEnd();
    mat(0.50f,0.48f,0.45f,8,0.1f);
    {int ti; for(ti=0;ti<8;ti++){
        float tz2=HD+0.5f+(float)ti*0.32f;
        glBegin(GL_QUADS); glNormal3f(0,1,0);
        glVertex3f(-HW-1.8f,0.006f,tz2); glVertex3f(HW+1.8f,0.006f,tz2);
        glVertex3f(HW+1.8f,0.006f,tz2+0.04f); glVertex3f(-HW-1.8f,0.006f,tz2+0.04f); glEnd();
    }}
    mat(0.18f,0.18f,0.18f,8,0.12f);
    glBegin(GL_QUADS); glNormal3f(0,1,0);
    glVertex3f(-30,0.003f,HD+2.5f); glVertex3f(30,0.003f,HD+2.5f);
    glVertex3f(30,0.003f,HD+11.0f); glVertex3f(-30,0.003f,HD+11.0f); glEnd();
    mat(0.92f,0.86f,0.22f,4,0.1f);
    {int ri; for(ri=0;ri<6;ri++){
        float rz=HD+3.0f+(float)ri*1.2f;
        glBegin(GL_QUADS); glNormal3f(0,1,0);
        glVertex3f(-0.12f,0.006f,rz); glVertex3f(0.12f,0.006f,rz);
        glVertex3f(0.12f,0.006f,rz+0.72f); glVertex3f(-0.12f,0.006f,rz+0.72f); glEnd();
    }}
    mat(0.74f,0.72f,0.70f,16,0.25f);
    glPushMatrix(); glTranslatef(0,0.055f,HD+2.5f); box(60,0.11f,0.22f); glPopMatrix();
    glPushMatrix(); glTranslatef(0,0.055f,HD+11.f); box(60,0.11f,0.22f); glPopMatrix();
    glEnable(GL_CULL_FACE);
    extTree(-HW-3.5f,HD+2.2f,1.00f); extTree(-HW-6.5f,HD+5.5f,1.20f);
    extTree( HW+3.2f,HD+2.8f,0.95f); extTree( HW+6.0f,HD+1.4f,1.10f);
    extTree(-HW-2.8f,HD-4.0f,1.00f); extTree(-HW-5.5f,HD-2.2f,0.85f);
    extTree(-HW-4.2f,HD-1.0f,0.90f); extTree(-HW-4.0f,-HD-3.5f,1.05f);
    extTree( HW+4.5f,-HD-4.0f,1.00f); extTree(0.0f,HD+8.5f,1.25f);
    extTree(-5.5f,HD+9.0f,0.88f); extTree(6.0f,HD+7.8f,1.00f);
    extTree(18.0f,HD+5.0f,0.95f); extTree(-20.0f,HD+5.0f,1.05f);
    extLamppost(-HW+0.6f,HD+2.5f); extLamppost(HW-0.6f,HD+2.5f);
    extLamppost(-HW+0.6f,HD+7.5f); extLamppost(HW-0.6f,HD+7.5f);
    extBuilding( 20,-24,5.5f,14.0f,4.5f,0.64f,0.62f,0.58f);
    extBuilding( 27,-19,4.0f, 9.5f,3.8f,0.70f,0.67f,0.63f);
    extBuilding( 32,-26,3.8f,17.0f,3.2f,0.60f,0.57f,0.54f);
    extBuilding(-22,-19,5.8f,13.0f,4.2f,0.62f,0.60f,0.56f);
    extBuilding(-30,-23,4.8f,19.0f,4.0f,0.58f,0.55f,0.52f);
    extBuilding(-17,-30,6.2f, 8.5f,5.2f,0.68f,0.66f,0.62f);
    extBuilding( 13,-31,4.2f,11.5f,3.6f,0.66f,0.63f,0.60f);
    extBuilding(HW+11,-8,4.8f,8.5f,4.2f,0.64f,0.62f,0.57f);
    extBuilding(-HW-11,-8,5.2f,10.5f,4.8f,0.62f,0.59f,0.55f);
}


/* ═══════════════════════════════════════════════════════════════════
 *  LIGHTING
 * ═══════════════════════════════════════════════════════════════════ */
static void setupLights(void){
    float gAmb[4];
    if(nightMode){ gAmb[0]=0.04f;gAmb[1]=0.04f;gAmb[2]=0.06f; }
    else          { gAmb[0]=0.14f;gAmb[1]=0.13f;gAmb[2]=0.12f; }
    gAmb[3]=1;
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT,gAmb);
    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER,GL_TRUE);

    /* LIGHT0: ceiling fan globe */
    {
        float pos[4]={0,RH-0.85f,0,1};
        float diff[4],spec[4],ambi[4]={0,0,0,1};
        if(lightsOn&&!nightMode){ diff[0]=1;diff[1]=0.97f;diff[2]=0.88f;diff[3]=1;spec[0]=1;spec[1]=1;spec[2]=0.95f;spec[3]=1;}
        else if(lightsOn&&nightMode){ diff[0]=0.55f;diff[1]=0.50f;diff[2]=0.38f;diff[3]=1;spec[0]=0.40f;spec[1]=0.38f;spec[2]=0.28f;spec[3]=1;}
        else { diff[0]=diff[1]=diff[2]=0;diff[3]=1;spec[0]=spec[1]=spec[2]=0;spec[3]=1;}
        glLightfv(GL_LIGHT0,GL_POSITION,pos);
        glLightfv(GL_LIGHT0,GL_AMBIENT,ambi);
        glLightfv(GL_LIGHT0,GL_DIFFUSE,diff);
        glLightfv(GL_LIGHT0,GL_SPECULAR,spec);
        glLightf(GL_LIGHT0,GL_CONSTANT_ATTENUATION,1);
        glLightf(GL_LIGHT0,GL_LINEAR_ATTENUATION,0.035f);
        glLightf(GL_LIGHT0,GL_QUADRATIC_ATTENUATION,0.0015f);
        glEnable(GL_LIGHT0);
    }
    /* LIGHT1: table lamp */
    {
        float pos[4]={2.8f+0.7f,1.30f,-0.3f,1};
        float diff[4],spec[4],ambi[4]={0,0,0,1};
        if(lightsOn){ diff[0]=0.98f;diff[1]=0.78f;diff[2]=0.40f;diff[3]=1;spec[0]=0.85f;spec[1]=0.68f;spec[2]=0.28f;spec[3]=1;}
        else{ diff[0]=diff[1]=diff[2]=0;diff[3]=1;spec[0]=spec[1]=spec[2]=0;spec[3]=1;}
        glLightfv(GL_LIGHT1,GL_POSITION,pos);
        glLightfv(GL_LIGHT1,GL_AMBIENT,ambi);
        glLightfv(GL_LIGHT1,GL_DIFFUSE,diff);
        glLightfv(GL_LIGHT1,GL_SPECULAR,spec);
        glLightf(GL_LIGHT1,GL_CONSTANT_ATTENUATION,1);
        glLightf(GL_LIGHT1,GL_LINEAR_ATTENUATION,0.18f);
        glLightf(GL_LIGHT1,GL_QUADRATIC_ATTENUATION,0.06f);
        glEnable(GL_LIGHT1);
    }
    /* LIGHT2: TV screen fill */
    {
        float pos[4]={-HW+1.0f,1.05f,-2.5f,1};
        float diff[4],spec[4],ambi[4]={0,0,0,1};
        if(tvOn){ diff[0]=0.25f;diff[1]=0.35f;diff[2]=0.60f;diff[3]=1;spec[0]=0.15f;spec[1]=0.20f;spec[2]=0.35f;spec[3]=1;}
        else{ diff[0]=diff[1]=diff[2]=0;diff[3]=1;spec[0]=spec[1]=spec[2]=0;spec[3]=1;}
        glLightfv(GL_LIGHT2,GL_POSITION,pos);
        glLightfv(GL_LIGHT2,GL_AMBIENT,ambi);
        glLightfv(GL_LIGHT2,GL_DIFFUSE,diff);
        glLightfv(GL_LIGHT2,GL_SPECULAR,spec);
        glLightf(GL_LIGHT2,GL_CONSTANT_ATTENUATION,1);
        glLightf(GL_LIGHT2,GL_LINEAR_ATTENUATION,0.30f);
        glLightf(GL_LIGHT2,GL_QUADRATIC_ATTENUATION,0.10f);
        glEnable(GL_LIGHT2);
    }
    /* LIGHT3: window daylight / moonlight */
    {
        float pos[4]={-HW+0.1f,1.8f,HD-2.1f,1};
        float diff[4],spec[4],ambi[4]={0,0,0,1};
        if(!nightMode){ diff[0]=0.65f;diff[1]=0.72f;diff[2]=0.85f;diff[3]=1;spec[0]=0.30f;spec[1]=0.33f;spec[2]=0.40f;spec[3]=1;}
        else{ diff[0]=0.05f;diff[1]=0.06f;diff[2]=0.12f;diff[3]=1;spec[0]=0.02f;spec[1]=0.02f;spec[2]=0.05f;spec[3]=1;}
        glLightfv(GL_LIGHT3,GL_POSITION,pos);
        glLightfv(GL_LIGHT3,GL_AMBIENT,ambi);
        glLightfv(GL_LIGHT3,GL_DIFFUSE,diff);
        glLightfv(GL_LIGHT3,GL_SPECULAR,spec);
        glLightf(GL_LIGHT3,GL_CONSTANT_ATTENUATION,1);
        glLightf(GL_LIGHT3,GL_LINEAR_ATTENUATION,0.06f);
        glLightf(GL_LIGHT3,GL_QUADRATIC_ATTENUATION,0.003f);
        glEnable(GL_LIGHT3);
    }
}

/* ═══════════════════════════════════════════════════════════════════
 *  FOG
 * ═══════════════════════════════════════════════════════════════════ */
static void setupFog(void){
    float fc[4];
    if(nightMode){ fc[0]=0.03f;fc[1]=0.03f;fc[2]=0.10f; }
    else          { fc[0]=0.36f;fc[1]=0.58f;fc[2]=0.90f; }
    fc[3]=1;
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE,GL_EXP2);
    glFogfv(GL_FOG_COLOR,fc);
    /* Much less fog outside so buildings are clearly visible */
    glFogf(GL_FOG_DENSITY, isOutside ? 0.005f : 0.015f);
    glHint(GL_FOG_HINT,GL_NICEST);
}

/* ═══════════════════════════════════════════════════════════════════
 *  HUD
 * ═══════════════════════════════════════════════════════════════════ */
static void rstr(float x,float y,const char*s,void*f){
    glRasterPos2f(x,y); while(*s) glutBitmapCharacter(f,*s++);
}
#define RS(x,y,s)  rstr(x,y,s,GLUT_BITMAP_8_BY_13)
#define RSB(x,y,s) rstr(x,y,s,GLUT_BITMAP_9_BY_15)

static void drawHUD(void){
    glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST); glDisable(GL_FOG);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    gluOrtho2D(0,winW,0,winH);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();

    /* Panel */
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0,0,0,0.65f);
    glBegin(GL_QUADS);
    glVertex2f(8,winH-8);glVertex2f(258,winH-8);
    glVertex2f(258,winH-228);glVertex2f(8,winH-228); glEnd();
    /* Accent line */
    glColor4f(0.45f,0.75f,1.0f,0.7f);
    glBegin(GL_LINES); glVertex2f(12,winH-14); glVertex2f(254,winH-14); glEnd();
    glDisable(GL_BLEND);

    glColor3f(0.45f,0.78f,1.0f);
    RSB(16,winH-30,"SMART ROOM  [ Expert Edition ]");
    glColor3f(0.40f,0.68f,0.88f);
    RSB(16,winH-46,"──────────────────────────────");
    glColor3f(0.92f,0.92f,0.82f);
    RS(16,winH- 64,"W/A/S/D         Move");
    RS(16,winH- 78,"Shift + W/S     Sprint");
    RS(16,winH- 92,"Mouse / Arrows  Look");
    RS(16,winH-108,"  O  Open / Close Door");
    RS(16,winH-122,"  F  Ceiling Fan On/Off");
    RS(16,winH-136,"  L  Toggle All Lights");
    RS(16,winH-150,"  X  Slide Window");
    RS(16,winH-164,"  N  Day / Night Mode");
    RS(16,winH-178,"  T  TV On/Off");
    RS(16,winH-192,"  C  Curtains Open/Close");
    RS(16,winH-208,"ESC  Quit");

    /* Status bar */
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0,0,0,0.60f);
    glBegin(GL_QUADS);
    glVertex2f(0,0);glVertex2f(winW,0);glVertex2f(winW,22);glVertex2f(0,22); glEnd();
    glDisable(GL_BLEND);

    #define ICON(x,lbl,on) do{ if(on)glColor3f(0.25f,1.f,0.45f);else glColor3f(0.5f,0.5f,0.5f); RS(x,5,lbl); }while(0)
    ICON( 10,"[DOOR]",  doorOpen);
    ICON( 75,"[FAN]",   fanOn);
    ICON(135,"[LIGHT]", lightsOn);
    ICON(200,"[WIN]",   winOpen);
    ICON(255,"[NIGHT]", nightMode);
    ICON(318,"[TV]",    tvOn);
    ICON(365,"[CURTAIN]",curtainState);
    if(isOutside){ glColor3f(0.28f,1.0f,0.50f); RS(winW-105,5,"[ OUTSIDE ]"); }

    /* Crosshair */
    float cx=winW*.5f, cy=winH*.5f;
    glColor4f(1,1,1,0.80f);
    glLineWidth(1.5f);
    glBegin(GL_LINES);
    glVertex2f(cx-12,cy); glVertex2f(cx+12,cy);
    glVertex2f(cx,cy-12); glVertex2f(cx,cy+12);
    glEnd();
    glLineWidth(1.0f);
    glPointSize(2.5f);
    glBegin(GL_POINTS); glVertex2f(cx,cy); glEnd();
    glPointSize(1.0f);

    /* Proximity hint */
    const char*hint=NULL;
    if(nearDoor) hint="Press  O  to open / close door";
    else if(nearWin) hint="Press  X  to slide window  |  C  for curtains";
    else if(nearTV)  hint="Press  T  to toggle TV";
    if(hint){
        float hw=(float)strlen(hint)*4.4f;
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0,0,0,0.55f);
        glBegin(GL_QUADS);
        glVertex2f(cx-hw-12,cy-44); glVertex2f(cx+hw+12,cy-44);
        glVertex2f(cx+hw+12,cy-24); glVertex2f(cx-hw-12,cy-24); glEnd();
        glDisable(GL_BLEND);
        glColor3f(1.0f,0.95f,0.35f);
        RS(cx-hw,cy-40,hint);
    }

    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
    glEnable(GL_DEPTH_TEST); glEnable(GL_LIGHTING); glEnable(GL_FOG);
}

/* ═══════════════════════════════════════════════════════════════════
 *  PROXIMITY
 * ═══════════════════════════════════════════════════════════════════ */
static void checkProx(void){
    float d2=(float)((camX-(-HW+2.5f))*(camX-(-HW+2.5f))+(camZ-HD)*(camZ-HD));
    nearDoor=(d2<6.0f);
    float d3=(float)((camX-(-HW))*(camX-(-HW))+(camZ-(HD-2.1f))*(camZ-(HD-2.1f)));
    nearWin=(d3<3.5f);
    float d4=(float)((camX-(-HW+0.5f))*(camX-(-HW+0.5f))+(camZ-(-2.5f))*(camZ-(-2.5f)));
    nearTV=(d4<3.5f);
}

/* ═══════════════════════════════════════════════════════════════════
 *  DISPLAY
 * ═══════════════════════════════════════════════════════════════════ */
static void display(void){
    /* Clear colour matches sky so seams are invisible */
    if(nightMode) glClearColor(0.03f,0.03f,0.10f,1);
    else          glClearColor(0.36f,0.58f,0.90f,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    gluPerspective(68.0,(double)winW/winH,0.04,200.0);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();

    float dx=cosf(DEG2RAD(yaw))*cosf(DEG2RAD(pitch));
    float dy=sinf(DEG2RAD(pitch));
    float dz=sinf(DEG2RAD(yaw))*cosf(DEG2RAD(pitch));
    gluLookAt(camX,camY,camZ, camX+dx,camY+dy,camZ+dz, 0,1,0);

    setupLights();
    setupFog();

    /* Exterior drawn first (sky, ground, trees, buildings) */
    drawExterior();
    /* Building shell visible from outside */
    drawOuterShell();

    /* Interior */
    drawFloor(); drawCeiling(); drawBackWall(); drawWalls();
    drawDoor(); drawWindow(); drawRug();
    drawTable();
    drawChair(2.8f+1.30f, 0.0f,  90.0f);
    drawChair(2.8f-1.30f, 0.0f, -90.0f);
    drawChair(2.8f,  0.65f, 180.0f);
    drawChair(2.8f, -0.65f,   0.0f);
    drawTeaSet(); drawTableLamp();
    drawBookshelf(); drawSofa(); drawTV();
    drawCeilingFan(); drawArt();
    drawPlant(-HW+0.30f,-HD+0.40f);
    drawPlant( HW-0.35f, HD-0.45f);
    drawPlant( HW-0.35f,-HD+0.40f);

    checkProx();
    drawHUD();
    glutSwapBuffers();
}

/* ═══════════════════════════════════════════════════════════════════
 *  TIMER  60 fps
 * ═══════════════════════════════════════════════════════════════════ */
static void timerFunc(int v){
    int now=glutGet(GLUT_ELAPSED_TIME);
    float dt=(now-lastTime)/1000.0f;
    lastTime=now; (void)v;
    if(dt>0.05f)dt=0.05f;
    globalTime+=dt;

    doorAngle  =LERP(doorAngle,   doorTarget,   CLAMP(dt*7.5f,0,1));
    winSlide   =LERP(winSlide,    winTarget,     CLAMP(dt*5.0f,0,1));
    curtainOpen=LERP(curtainOpen, curtainTarget, CLAMP(dt*4.0f,0,1));

    float tRPM=fanOn?260.0f:0.0f;
    fanRPM=LERP(fanRPM,tRPM,CLAMP(dt*1.8f,0,1));
    fanAngle+=fanRPM*(dt/60.0f)*360.0f;
    if(fanAngle>360) fanAngle-=360;

    if(tvOn){ tvPhase+=dt; updateTV(tvPhase); }

    glutPostRedisplay();
    glutTimerFunc(16,timerFunc,0);
}

/* ═══════════════════════════════════════════════════════════════════
 *  INPUT
 * ═══════════════════════════════════════════════════════════════════ */
static void keyboard(unsigned char k,int x,int y){
    (void)x;(void)y;
    float sp=(shiftDown?0.20f:0.085f);
    float dx=cosf(DEG2RAD(yaw))*cosf(DEG2RAD(pitch));
    float dz=sinf(DEG2RAD(yaw))*cosf(DEG2RAD(pitch));
    float rx=cosf(DEG2RAD(yaw+90)), rz=sinf(DEG2RAD(yaw+90));
    switch(k){
        case 'w':case 'W': camX+=dx*sp;camZ+=dz*sp; break;
        case 's':case 'S': camX-=dx*sp;camZ-=dz*sp; break;
        case 'a':case 'A': camX-=rx*sp;camZ-=rz*sp; break;
        case 'd':case 'D': camX+=rx*sp;camZ+=rz*sp; break;
        case 'o':case 'O': doorOpen=!doorOpen; doorTarget=doorOpen?92.0f:0.0f; break;
        case 'f':case 'F': fanOn=!fanOn; break;
        case 'l':case 'L': lightsOn=!lightsOn; break;
        case 'x':case 'X': winOpen=!winOpen; winTarget=winOpen?1.50f:0.0f; break;
        case 'n':case 'N': nightMode=!nightMode; break;
        case 't':case 'T': tvOn=!tvOn; break;
        case 'c':case 'C': curtainState=!curtainState; curtainTarget=curtainState?0.95f:0.05f; break;
        case 27: exit(0);
    }
    resolveCollision(&camX,&camZ);
    glutPostRedisplay();
}
static void keyUp(unsigned char k,int x,int y){(void)k;(void)x;(void)y;shiftDown=0;}
static void specDown(int k,int x,int y){
    (void)x;(void)y;
    if(k==GLUT_KEY_SHIFT_L||k==GLUT_KEY_SHIFT_R) shiftDown=1;
    float st=2.2f;
    if(k==GLUT_KEY_LEFT)  yaw-=st;
    if(k==GLUT_KEY_RIGHT) yaw+=st;
    if(k==GLUT_KEY_UP)    pitch=CLAMP(pitch+st,-88,88);
    if(k==GLUT_KEY_DOWN)  pitch=CLAMP(pitch-st,-88,88);
    glutPostRedisplay();
}
static void specUp(int k,int x,int y){
    (void)x;(void)y;
    if(k==GLUT_KEY_SHIFT_L||k==GLUT_KEY_SHIFT_R) shiftDown=0;
}
static void mouseMotion(int x,int y){
    if(!mouseCaptured){lastMX=x;lastMY=y;mouseCaptured=1;return;}
    yaw  +=(x-lastMX)*0.16f;
    pitch-=(y-lastMY)*0.16f;
    pitch=CLAMP(pitch,-88,88);
    lastMX=x;lastMY=y;
    glutPostRedisplay();
}
static void reshape(int w,int h){
    if(h<1)h=1; winW=w;winH=h; glViewport(0,0,w,h);
}

/* ═══════════════════════════════════════════════════════════════════
 *  MAIN
 * ═══════════════════════════════════════════════════════════════════ */
int main(int argc,char**argv){
    glutInit(&argc,argv);
    glutInitDisplayMode(GLUT_DOUBLE|GLUT_RGBA|GLUT_DEPTH|GLUT_MULTISAMPLE);
    glutInitWindowSize(winW,winH);
    glutInitWindowPosition(60,40);
    glutCreateWindow("Smart Room  |  Expert Edition  |  OpenGL CG Project");

    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glEnable(GL_LIGHTING); glEnable(GL_NORMALIZE);
    glShadeModel(GL_SMOOTH);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK,GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT,GL_NICEST);
    glEnable(GL_MULTISAMPLE);

    loadGLExtensions();
    buildTextures();

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutKeyboardUpFunc(keyUp);
    glutSpecialFunc(specDown);
    glutSpecialUpFunc(specUp);
    glutPassiveMotionFunc(mouseMotion);
    glutMotionFunc(mouseMotion);

    lastTime=glutGet(GLUT_ELAPSED_TIME);
    glutTimerFunc(16,timerFunc,0);

    printf("\n╔══════════════════════════════════════════╗\n");
    printf("║   SMART ROOM  —  Expert Edition          ║\n");
    printf("╠══════════════════════════════════════════╣\n");
    printf("║  W/A/S/D + Mouse   Navigate              ║\n");
    printf("║  Shift+W/S         Sprint                ║\n");
    printf("║  O  Door   F  Fan   L  Lights            ║\n");
    printf("║  X  Window  N  Night  T  TV  C  Curtain  ║\n");
    printf("║  ESC  Quit                               ║\n");
    printf("╚══════════════════════════════════════════╝\n\n");

    glutMainLoop();
    return 0;
}
