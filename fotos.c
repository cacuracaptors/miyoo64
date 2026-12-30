/* fotos folha <cols> <div> <saida.png> a.ppm b.ppm ... : painel (reduz por div)
 * fotos pisca <limiar> <dir> <n0> <n1> : pontos que mudam so num quadro ou dois (antes ~= depois) nos shot_N.ppm
 * fotos corte <x> <y> <w> <h> <zoom> <cols> <saida.png> a.ppm ... */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
static unsigned char *rd(const char *p,int*w,int*h){FILE*f=fopen(p,"rb");if(!f)return 0;int m;if(fscanf(f,"P6 %d %d %d",w,h,&m)!=3){fclose(f);return 0;}fgetc(f);unsigned char*d=malloc(*w**h*3);if(fread(d,3,*w**h,f)==0){}fclose(f);return d;}
int main(int c,char**v){
 stbi_write_png_compression_level=9;
 if(!strcmp(v[1],"dif")){for(int i=2;i+1<c;i+=2){int w,h;unsigned char*a=rd(v[i],&w,&h),*b=rd(v[i+1],&w,&h);if(!a||!b)continue;int n=0,g=0,m=0,x0=w,x1=0,y0=h,y1=0,q=0;for(int k=0;k<w*h;k++){int d=0;for(int j=0;j<3;j++){int t=abs(a[k*3+j]-b[k*3+j]);if(t>d)d=t;}if(d){n++;if(d>16)g++;if(d>m)m=d;int x=k%w,y=k/w;if(x<x0)x0=x;if(x>x1)x1=x;if(y<y0)y0=y;if(y>y1)y1=y;if(q<6){printf("  (%d,%d) %02x%02x%02x->%02x%02x%02x",x,y,a[k*3],a[k*3+1],a[k*3+2],b[k*3],b[k*3+1],b[k*3+2]);q++;}}}printf("\n%s: dif %d grandes %d max %d x %d-%d y %d-%d\n",v[i],n,g,m,x0,x1,y0,y1);free(a);free(b);}return 0;}
 if(!strcmp(v[1],"hash")){for(int i=2;i<c;i++){int w,h;unsigned char*d=rd(v[i],&w,&h);if(!d)continue;unsigned x=2166136261u;for(int k=0;k<w*h;k++)x=(x^((unsigned)d[k*3]<<16|d[k*3+1]<<8|d[k*3+2]))*16777619u;printf("%s %08x\n",v[i],x);free(d);}return 0;}
 if(!strcmp(v[1],"pisca")){int L=atoi(v[2]),a=atoi(v[4]),b=atoi(v[5]);unsigned char*q[4]={0};int w,h;char p[400];
  for(int n=a;n<=b;n++){free(q[0]);q[0]=q[1];q[1]=q[2];q[2]=q[3];sprintf(p,"%s/frame_%06d.ppm",v[3],n);q[3]=rd(p,&w,&h);if(!q[0]||!q[1]||!q[2]||!q[3])continue;
   for(int k=1;k<=2;k++){ /* k quadros diferentes */
    unsigned char*A=q[0],*M=q[1],*Z=k==1?q[2]:q[3];int cnt=0,x0=w,x1=0,y0=h,y1=0;long s[6]={0};
    for(int i=0;i<w*h;i++){int d=0,e=0;for(int j=0;j<3;j++){d+=abs(A[i*3+j]-Z[i*3+j]);int t1=abs(A[i*3+j]-M[i*3+j]);e+=t1;}
     if(k==2){int e2=0;for(int j=0;j<3;j++)e2+=abs(A[i*3+j]-q[2][i*3+j]);if(e2<e)e=e2;}
     if(e>L&&d*4<e){cnt++;int x=i%w,y=i/w;if(x<x0)x0=x;if(x>x1)x1=x;if(y<y0)y0=y;if(y>y1)y1=y;for(int j=0;j<3;j++){s[j]+=A[i*3+j];s[3+j]+=M[i*3+j];}}}
    if(cnt>=12)printf("quadro %d (%d): %d pontos x %d-%d y %d-%d cor %ld,%ld,%ld -> %ld,%ld,%ld\n",n-2,k,cnt,x0,x1,y0,y1,s[0]/cnt,s[1]/cnt,s[2]/cnt,s[3]/cnt,s[4]/cnt,s[5]/cnt);}}
  return 0;}
 int fo=!strcmp(v[1],"folha");int cols=atoi(v[fo?2:7]),dv=fo?atoi(v[3]):1,z=fo?1:atoi(v[6]);const char*out=v[fo?4:8];int s=fo?5:9,n=c-s,w,h;unsigned char*O=0;int W=0,H=0,cw=0,ch=0,X=0,Y=0;
 for(int i=0;i<n;i++){unsigned char*d=rd(v[s+i],&w,&h);if(!d)continue;if(!O){if(fo){cw=w/dv;ch=h/dv;}else{X=atoi(v[2]);Y=atoi(v[3]);cw=atoi(v[4])*z;ch=atoi(v[5])*z;}W=cols*(cw+2);H=(n+cols-1)/cols*(ch+2);O=calloc(W*H,3);}
  for(int y=0;y<ch;y++)for(int x=0;x<cw;x++){int sx=fo?x*dv:X+x/z,sy=fo?y*dv:Y+y/z;if(sx>=w||sy>=h)continue;unsigned char*o=O+((i/cols*(ch+2)+y)*W+(i%cols)*(cw+2)+x)*3;
   if(fo&&dv>1){for(int j=0;j<3;j++){int t=0;for(int a=0;a<dv;a++)for(int b=0;b<dv;b++)t+=d[((sy+a)*w+sx+b)*3+j];o[j]=t/(dv*dv);}}else memcpy(o,d+(sy*w+sx)*3,3);}
  free(d);}
 return O?!stbi_write_png(out,W,H,3,O,W*3):1;}
