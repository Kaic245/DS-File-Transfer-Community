#include "ui/dashboard.h"
#include "utils/qrcodegen.h"
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

namespace ui {
static u16 *upper, *lower;
static const u16 bg=RGB15(3,6,10)|BIT(15), panel=RGB15(6,11,16)|BIT(15),
    accent=RGB15(10,27,23)|BIT(15), white=RGB15(29,31,31)|BIT(15),
    muted=RGB15(19,24,27)|BIT(15), dark=RGB15(2,8,8)|BIT(15);
// Five columns, seven rows. Uppercase characters keep the interface readable on the DS.
static const unsigned char glyph[36][7]={
{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
{30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
{30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
{17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,1,14}
};
static void rect(u16* b,int x,int y,int w,int h,u16 c) {
    if(!b)return;
    for(int j=y;j<y+h && j<192;++j)for(int i=x;i<x+w && i<256;++i)
        if(i>=0 && j>=0)b[j*256+i]=c;
}
static void text(u16* b,int x,int y,const char* s,u16 color,int max=40) {
    if(!s)return;
    for(int n=0;*s && n<max && x<251;++s,++n,x+=6) {
        unsigned char c=(unsigned char)*s; if(c>='a' && c<='z')c-=32;
        unsigned char rows[7]={}; const unsigned char* g=rows;
        if(c>='A' && c<='Z')g=glyph[c-'A'];
        else if(c>='0' && c<='9')g=glyph[26+c-'0'];
        else if(c==':') {rows[2]=4;rows[5]=4;}
        else if(c=='.')rows[6]=4;
        else if(c=='/') {rows[0]=1;rows[1]=2;rows[2]=2;rows[3]=4;rows[4]=8;rows[5]=8;rows[6]=16;}
        else if(c=='-')rows[3]=14;
        else if(c=='_')rows[6]=31;
        else if(c=='%') {rows[0]=17;rows[1]=2;rows[2]=4;rows[3]=4;rows[4]=8;rows[5]=17;}
        else if(c=='>') {rows[1]=8;rows[2]=4;rows[3]=2;rows[4]=4;rows[5]=8;}
        else if(c!=' ') {rows[0]=14;rows[1]=17;rows[2]=2;rows[3]=4;rows[5]=4;}
        for(int r=0;r<7;++r)for(int k=0;k<5;++k)
            if(g[r] & (1<<(4-k)))rect(b,x+k,y+r,1,1,color);
    }
}
void init() {
    videoSetMode(MODE_5_2D); vramSetBankA(VRAM_A_MAIN_BG);
    int a=bgInit(2,BgType_Bmp16,BgSize_B16_256x256,0,0); upper=bgGetGfxPtr(a);
    videoSetModeSub(MODE_5_2D); vramSetBankC(VRAM_C_SUB_BG);
    int b=bgInitSub(2,BgType_Bmp16,BgSize_B16_256x256,0,0); lower=bgGetGfxPtr(b);
    rect(upper,0,0,256,192,bg);rect(lower,0,0,256,192,bg);
}
static char oldUrl[48]="";
static uint8_t qrTemp[qrcodegen_BUFFER_LEN_FOR_VERSION(4)], qrCode[qrcodegen_BUFFER_LEN_FOR_VERSION(4)];
void top(const char* url,const char* state,const char* file,unsigned received,unsigned total,bool verifying,bool portuguese) {
    const char* u=url?url:"";
    if(strcmp(oldUrl,u) || !oldUrl[0]) {
        snprintf(oldUrl,sizeof(oldUrl),"%s",u);
        rect(upper,0,0,256,192,bg);
        rect(upper,0,0,256,22,panel);rect(upper,0,21,256,2,accent);
        text(upper,8,7,"DS FILE TRANSFER",accent);
        if(*u && qrcodegen_encodeText(u,qrTemp,qrCode,qrcodegen_Ecc_LOW,1,4,qrcodegen_Mask_AUTO,true)) {
            int size=qrcodegen_getSize(qrCode), scale=132/(size+8);
            int side=(size+8)*scale, left=8, top=29;
            rect(upper,left,top,side,side,white);
            for(int y=0;y<size;++y)for(int x=0;x<size;++x)
                if(qrcodegen_getModule(qrCode,x,y))
                    rect(upper,left+(x+4)*scale,top+(y+4)*scale,scale,scale,dark);
        }
    }
    rect(upper,148,29,108,134,panel);
    text(upper,154,35,state,accent,16);
    if(file && *file) {
        text(upper,154,52,file,white,16);
        char size[22]; snprintf(size,sizeof(size),"%u/%u KB",received/1024,total/1024);
        text(upper,154,69,size,muted,16);
        unsigned percent=total?(unsigned)((uint64_t)received*100/total):100;
        rect(upper,154,86,92,8,bg);rect(upper,154,86,(92*percent)/100,8,accent);
        char pc[12];snprintf(pc,sizeof(pc),"%u%%",percent);text(upper,154,100,pc,white);
        if(verifying)text(upper,154,117,state,accent,16);
    } else if(*u) {text(upper,154,55,portuguese?"LEIA O QR":"SCAN QR",white,16);text(upper,154,69,portuguese?"OU ABRA O URL":"OR OPEN URL",muted,16);}
    rect(upper,0,166,256,26,panel);
    text(upper,8,175,*u?u:"DS FILE TRANSFER",white,40);
}
void menu(const char* title,const char* const* lines,unsigned count,unsigned selected,const char* footer) {
    rect(lower,0,0,256,192,bg);rect(lower,0,0,256,25,panel);
    rect(lower,0,24,256,2,accent);text(lower,8,8,title,accent,40);
    for(unsigned i=0;i<count && i<8;++i) {
        int y=31+i*18;
        rect(lower,6,y,244,16,i==selected?panel:bg);
        if(i==selected)rect(lower,6,y,3,16,accent);
        text(lower,14,y+4,lines[i],i==selected?white:muted,39);
    }
    rect(lower,0,178,256,14,panel);text(lower,8,181,footer,muted,40);
}
}
