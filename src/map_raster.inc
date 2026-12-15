/* Map-only path: original corner normals, smooth lighting, authored double-sided
 * surfaces and near-plane clipping. Geometry is never simplified or moved. */
static Vec3 map_mix(Vec3 a,Vec3 b,float t){return (Vec3){a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};}
static float map_dot(Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static Vec3 map_normal(Vec3 a){float n=sqrtf(map_dot(a,a));return n>0?(Vec3){a.x/n,a.y/n,a.z/n}:(Vec3){0,1,0};}
static float map_srgb(float c){c=maximum(0,minimum(1,c));return 255*(c<=.0031308f?12.92f*c:1.055f*powf(c,1/2.4f)-.055f);}
static Vec3 map_view_direction(bool rear){
 return rear?(Vec3){-.8660254f,.5f,0}:(Vec3){0,.5f,-.8660254f};
}
static Vec3 map_light(const MapTriangle *t,int i,Vec3 light,Vec3 view,Vec3 halfway){
 Vec3 n=map_normal(t->n[i]);
 if(t->double_sided&&map_dot(n,view)<0)n=(Vec3){-n.x,-n.y,-n.z};
 float diffuse=maximum(0,map_dot(n,light)),rough=maximum(.04f,t->roughness);
 float highlight=maximum(0,map_dot(n,halfway));
 float spec=powf(highlight,minimum(256,2/(rough*rough)))*diffuse;
 float coat_rough=maximum(.04f,t->coat_roughness);
 float coat=t->clearcoat>0?.12f*t->clearcoat*powf(highlight,minimum(512,2/(coat_rough*coat_rough)))*diffuse:0;
 float c[3];for(int k=0;k<3;k++){
  float reflectance=.04f*t->specular*(1-t->metallic)+t->base[k]*t->metallic;
  c[k]=map_srgb(t->base[k]*(.5f+.5f*diffuse*(1-t->metallic))+reflectance*spec*.6f+coat+t->emission[k]);
 }
 return (Vec3){c[0],c[1],c[2]};
}

/* Both views use fixed lights. This receives only loader-owned memory. */
static void prepare_map_lighting(const MapModel *model,Vec3 *output[2]){
 Vec3 light=map_normal((Vec3){-.4f,.8f,-.6f});
 for(int i=0;i<2;i++){
  Vec3 *colors=malloc((size_t)model->count*3*sizeof *colors);
  if(!colors)continue;
  Vec3 view=map_view_direction(i!=0);
  Vec3 halfway=map_normal((Vec3){light.x+view.x,light.y+view.y,light.z+view.z});
  for(int face=0;face<model->count;face++)
   for(int corner=0;corner<3;corner++)
    colors[face*3+corner]=map_light(&model->triangles[face],corner,light,view,halfway);
  output[i]=colors;
 }
}
static Uint32 map_pixel(float red,float green,float blue){
 Uint32 r=(Uint32)maximum(0,minimum(255,red));
 Uint32 g=(Uint32)maximum(0,minimum(255,green));
 Uint32 b=(Uint32)maximum(0,minimum(255,blue));
 return 0xff000000u|(r<<16)|(g<<8)|b;
}

typedef struct {float x,y,low,high,slope;} MapScanEdge;

#if defined(__SSE2__)
/* Advance colors and depth in the same order as the scalar loop, then
 * divide four accepted pixels together. Keep exact division for parity. */
static int map_shade_four(int index,int count,float value[4],const float dx[4]){
 __m128 data=_mm_loadu_ps(value),step=_mm_loadu_ps(dx);
 const __m128 one=_mm_set1_ps(1),zero=_mm_setzero_ps(),max_color=_mm_set1_ps(255);
 const __m128i alpha=_mm_set1_epi32((int)0xff000000u);
 int done=0;
 for(;done+4<=count;done+=4,index+=4){
  __m128 a=data,b=_mm_add_ps(a,step),c=_mm_add_ps(b,step),d=_mm_add_ps(c,step);
  data=_mm_add_ps(d,step);
  _MM_TRANSPOSE4_PS(a,b,c,d);
  __m128 old_depth=_mm_loadu_ps(depths+index);
  __m128 visible=_mm_cmpgt_ps(a,old_depth);
  int mask_bits=_mm_movemask_ps(visible);
  if(!mask_bits)continue;
  __m128 z=_mm_div_ps(one,a);
  __m128i red=_mm_cvttps_epi32(_mm_max_ps(zero,_mm_min_ps(max_color,_mm_mul_ps(b,z))));
  __m128i green=_mm_cvttps_epi32(_mm_max_ps(zero,_mm_min_ps(max_color,_mm_mul_ps(c,z))));
  __m128i blue=_mm_cvttps_epi32(_mm_max_ps(zero,_mm_min_ps(max_color,_mm_mul_ps(d,z))));
  __m128i rgb=_mm_or_si128(alpha,_mm_or_si128(_mm_slli_epi32(red,16),
                     _mm_or_si128(_mm_slli_epi32(green,8),blue)));
  if(mask_bits!=15){
   __m128i mask=_mm_castps_si128(visible);
   __m128i old_rgb=_mm_loadu_si128((const __m128i *)(pixels+index));
   rgb=_mm_or_si128(_mm_and_si128(mask,rgb),_mm_andnot_si128(mask,old_rgb));
   a=_mm_max_ps(a,old_depth);
  }
  _mm_storeu_ps(depths+index,a);
  _mm_storeu_si128((__m128i *)(pixels+index),rgb);
 }
 _mm_storeu_ps(value,data);
 return done;
}
#endif

static void map_raster_screen(Vec3 a,Vec3 b,Vec3 c,Vec3 ca,Vec3 cb,Vec3 cc,bool two_sided,int row_begin,int row_end){
 float area=edge(a,b,c.x,c.y);
 if(area<0&&two_sided){Vec3 tmp=b;b=c;c=tmp;tmp=cb;cb=cc;cc=tmp;area=-area;}
 if(area<.001f)return;
 int x0=(int)maximum(0,floorf(minimum(a.x,minimum(b.x,c.x))));
 int x1=(int)minimum(frame_width-1,ceilf(maximum(a.x,maximum(b.x,c.x))));
 int y0=(int)maximum(0,floorf(minimum(a.y,minimum(b.y,c.y))));
 int y1=(int)minimum(frame_height-1,ceilf(maximum(a.y,maximum(b.y,c.y))));
 y0=y0<row_begin?row_begin:y0;y1=y1>=row_end?row_end-1:y1;
 if(x0>x1||y0>y1)return;
 bool flat=ca.x==cb.x && ca.x==cc.x && ca.y==cb.y && ca.y==cc.y &&
           ca.z==cb.z && ca.z==cc.z;
 Uint32 flat_pixel=flat?map_pixel(ca.x,ca.y,ca.z):0;
 float av[4]={1/a.z},bv[4]={1/b.z},cv[4]={1/c.z},dx[4],dy[4];
 if(!flat){
  av[1]=ca.x*av[0];av[2]=ca.y*av[0];av[3]=ca.z*av[0];
  bv[1]=cb.x*bv[0];bv[2]=cb.y*bv[0];bv[3]=cb.z*bv[0];
  cv[1]=cc.x*cv[0];cv[2]=cc.y*cv[0];cv[3]=cc.z*cv[0];
 }
 int components=flat?1:4;
 for(int k=0;k<components;k++){
  dx[k]=((c.y-b.y)*(av[k]-cv[k])+(a.y-c.y)*(bv[k]-cv[k]))/area;
  dy[k]=((b.x-c.x)*(av[k]-cv[k])+(c.x-a.x)*(bv[k]-cv[k]))/area;
 }
 Vec3 vertices[3]={a,b,c};
 MapScanEdge edges[3];
 for(int j=0;j<3;j++){
  Vec3 v=vertices[j],q=vertices[(j+1)%3];
  edges[j]=(MapScanEdge){v.x,v.y,minimum(v.y,q.y),maximum(v.y,q.y),
                         q.y==v.y?0:(q.x-v.x)/(q.y-v.y)};
 }
 for(int y=y0;y<=y1;y++){
  float yy=y+.5f,lo=FLT_MAX,hi=-FLT_MAX;
  for(int j=0;j<3;j++){
   MapScanEdge e=edges[j];
   if(yy<e.low||yy>=e.high)continue;
   float xx=e.x+(yy-e.y)*e.slope;
   lo=minimum(lo,xx);hi=maximum(hi,xx);
  }
  if(lo>hi)continue;
  int first=(int)maximum(x0,ceilf(lo-.5f)),last=(int)minimum(x1,floorf(hi-.5f));float value[4];
  for(int k=0;k<components;k++)value[k]=av[k]+dx[k]*(first+.5f-a.x)+dy[k]*(yy-a.y);
  int index=y*frame_width+first;
  if(flat){
   float depth=value[0];
   for(int x=first;x<=last;x++,index++,depth+=dx[0]){
    if(depth>depths[index]){depths[index]=depth;pixels[index]=flat_pixel;}
   }
   continue;
  }
  if(dx[0]==0){
   /* Front-facing spans with constant depth need one reciprocal per row. */
   float z=1/value[0];
   for(int x=first;x<=last;x++,index++){
    if(value[0]>depths[index]){
     depths[index]=value[0];pixels[index]=map_pixel(value[1]*z,value[2]*z,value[3]*z);
    }
    for(int k=1;k<4;k++)value[k]+=dx[k];
   }
   continue;
  }
#if defined(__SSE2__)
  if(last-first>=7){
   int used=map_shade_four(index,last-first+1,value,dx);
   first+=used;index+=used;
  }
#endif
  for(int x=first;x<=last;x++,index++){
   if(value[0]>depths[index]){
    float z=1/value[0];
    depths[index]=value[0];pixels[index]=map_pixel(value[1]*z,value[2]*z,value[3]*z);
   }
   for(int k=0;k<4;k++)value[k]+=dx[k];
  }
 }
}
#include "map_workers.inc"
static Vec3 map_project_corner(const Vec3 *position, size_t corner) {
 if (!map_vertex_indices) return project(*position);
 MapProjectedVertex *entry = &map_projected_vertices[map_vertex_indices[corner]];
 if (entry->frame != map_projection_frame) {
  entry->screen = project(*position);
  entry->frame = map_projection_frame;
 }
 return entry->screen;
}

static void draw_map_triangle(const MapTriangle *t){
 Vec3 projected[3], source[3];
 unsigned visible = 0;
 int view=rear_camera?1:0;
 size_t offset=(size_t)(t-stage_model.triangles)*3;
 for (int i=0;i<3;i++) {
  projected[i] = map_project_corner(&t->v[i], offset+i);
  if (projected[i].z >= .2f) visible |= 1u << i;
 }
 if (!visible) return;
 if(map_colors[view]){
  for(int i=0;i<3;i++)source[i]=map_colors[view][offset+i];
 }else{
  Vec3 light=map_normal((Vec3){-.4f,.8f,-.6f}),dir=map_view_direction(rear_camera);
  Vec3 half=map_normal((Vec3){light.x+dir.x,light.y+dir.y,light.z+dir.z});
  for(int i=0;i<3;i++)source[i]=map_light(t,i,light,dir,half);
 }
 if (visible == 7) {
  map_raster_projected(projected[0], projected[1], projected[2],
                       source[0], source[1], source[2], t->double_sided != 0);
  return;
 }

 /* Project only new vertices generated at the near plane. */
 Vec3 polygon[4], colors[4];
 int count = 0;
 for(int i=0;i<3;i++){
  int j = (i+1)%3;
  bool inside = (visible & (1u << i)) != 0, next = (visible & (1u << j)) != 0;
  if (inside) {
   polygon[count] = projected[i];
   colors[count++] = source[i];
  }
  if (inside != next) {
   float f = (.2f-projected[i].z)/(projected[j].z-projected[i].z);
   polygon[count] = project(map_mix(t->v[i], t->v[j], f));
   colors[count++] = map_mix(source[i], source[j], f);
  }
 }
 for(int i=1;i+1<count;i++)
  map_raster_projected(polygon[0],polygon[i],polygon[i+1],colors[0],colors[i],colors[i+1],t->double_sided!=0);
}
