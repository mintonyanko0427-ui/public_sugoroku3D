/* Project once, then rasterize disjoint row bands. Each band keeps the original
 * triangle order, including equal-depth ties. No geometry or resolution loss.
 * SDL semaphores publish jobs and join every frame before buffers can change. */
typedef struct {
 Vec3 a,b,c;
 union {Vec3 shade[3];Uint32 solid;} fill;
 int first,last;
 bool two_sided,solid;
} MapRasterJob;
typedef struct {SDL_Thread *thread;SDL_sem *start,*done;int band;} MapWorker;
static MapWorker map_workers[7];
static int map_worker_count;
static bool map_workers_tried,map_workers_stop,map_collect,map_serial;
static MapRasterJob *map_jobs;
static size_t map_job_count,map_job_capacity;
static Sint64 map_row_work[RENDER_MAX_HEIGHT+1];
static Sint64 map_total_work;
static int map_band_rows[9];
static Uint32 *map_band_jobs;
static size_t map_band_capacity,map_band_offsets[9];
static bool map_buckets_ready;
static Uint32 map_clear_color;
static void clear_color_rows(int first,int end,Uint32 color){
 size_t offset=(size_t)first*frame_width,n=(size_t)(end-first)*frame_width;
 if(color==0xffffffffu)memset(pixels+offset,0xff,n*sizeof *pixels);
 else for(size_t i=offset;i<offset+n;i++)pixels[i]=color;
 memset(depths+offset,0,n*sizeof *depths);
}
static void clear_map_rows(int first,int end){
 clear_color_rows(first,end,0xffffffffu);
}
static void map_run_job(const MapRasterJob *job,int first,int last){
 if(job->solid)triangle_rows(job->a,job->b,job->c,job->fill.solid,first,last);
 else map_raster_screen(job->a,job->b,job->c,job->fill.shade[0],job->fill.shade[1],
                        job->fill.shade[2],job->two_sided,first,last);
}
static void map_run_band(int band){
 int first=map_band_rows[band],last=map_band_rows[band+1];
 if(first==last)return;
 clear_color_rows(first,last,map_clear_color);
 if(map_buckets_ready){
  for(size_t i=map_band_offsets[band];i<map_band_offsets[band+1];i++)
   map_run_job(&map_jobs[map_band_jobs[i]],first,last);
 }else{
  for(size_t i=0;i<map_job_count;i++){
   const MapRasterJob *job=&map_jobs[i];
   if(job->first<last && job->last>first)map_run_job(job,first,last);
  }
 }
}

/* Bin the submitted triangles after choosing the band boundaries. Keep
   insertion order inside each band so equal-depth surfaces agree exactly. */
static void map_build_buckets(int bands){
 Uint8 row_band[RENDER_MAX_HEIGHT];
 size_t counts[8]={0},next[8];
 for(int b=0;b<bands;b++)
  memset(row_band+map_band_rows[b],b,(size_t)(map_band_rows[b+1]-map_band_rows[b]));
 for(size_t i=0;i<map_job_count;i++){
  const MapRasterJob *job=&map_jobs[i];
  for(int b=row_band[job->first];b<=row_band[job->last-1];b++)counts[b]++;
 }
 map_band_offsets[0]=0;
 for(int b=0;b<bands;b++)next[b]=map_band_offsets[b],map_band_offsets[b+1]=next[b]+counts[b];
 size_t total=map_band_offsets[bands];
 map_buckets_ready=false;
 if(total>map_band_capacity){
  size_t capacity=total+total/4;
  Uint32 *jobs=realloc(map_band_jobs,capacity*sizeof *jobs);
  if(!jobs)return;
  map_band_jobs=jobs;map_band_capacity=capacity;
 }
 for(size_t i=0;i<map_job_count;i++){
  const MapRasterJob *job=&map_jobs[i];
  for(int b=row_band[job->first];b<=row_band[job->last-1];b++)
   map_band_jobs[next[b]++]=(Uint32)i;
 }
 map_buckets_ready=true;
}
static int map_worker_main(void *data){
 MapWorker *w=data;
 for(;;){SDL_SemWait(w->start);if(map_workers_stop)break;map_run_band(w->band);SDL_SemPost(w->done);}
 return 0;
}
static void map_work_finish(void){
 if(!map_collect)return;
 /* Split estimated work, not screen height. The ground can cover most of
  * the bottom of the screen while the top is almost empty. Count a small
  * constant per row for clearing, and a clipped span estimate per job. */
 int bands=map_worker_count+1,band=1;
 Sint64 row_cost=64,total=map_total_work+(Sint64)64*frame_height,running=0;
 map_band_rows[0]=0;
 for(int y=0;y<frame_height && band<bands;y++){
  row_cost+=map_row_work[y];
  running+=row_cost;
  while(band<bands && running*bands>=total*band)
   map_band_rows[band++]=y+1;
 }
 while(band<=bands)map_band_rows[band++]=frame_height;
 map_build_buckets(bands);
 for(int i=0;i<map_worker_count;i++)SDL_SemPost(map_workers[i].start);
 map_run_band(0);
 for(int i=0;i<map_worker_count;i++)SDL_SemWait(map_workers[i].done);
 map_collect=false;
}
static void map_work_begin(Uint32 clear_color){
 if(gpu.drawing){gpu_clear(clear_color);return;}
 if(!map_workers_tried){
  map_workers_tried=true;int count=SDL_GetCPUCount()-1;if(count>7)count=7;
  const char *setting=SDL_getenv("SUGOROKU_MAP_THREADS");
  if(setting){char *end;long n=strtol(setting,&end,10);if(end!=setting&&!*end&&n>=1&&n<=8)count=(int)n-1;}
  for(int i=0;i<count;i++){
   MapWorker *w=&map_workers[i];w->band=i+1;w->start=SDL_CreateSemaphore(0);w->done=SDL_CreateSemaphore(0);
   if(w->start&&w->done)w->thread=SDL_CreateThread(map_worker_main,"map raster",w);
   if(!w->thread){if(w->start)SDL_DestroySemaphore(w->start);if(w->done)SDL_DestroySemaphore(w->done);*w=(MapWorker){0};break;}
   map_worker_count++;
  }
 }
 map_job_count=0;map_collect=map_worker_count>0&&!map_serial;
 map_total_work=0;
 map_clear_color=clear_color;
 if(map_collect)memset(map_row_work,0,((size_t)frame_height+1)*sizeof *map_row_work);
 else clear_color_rows(0,frame_height,clear_color);
}

static void submit_raster_job(MapRasterJob job){
 Vec3 a=job.a,b=job.b,c=job.c;
 float area=edge(a,b,c.x,c.y);
 if((job.two_sided?fabsf(area):area)<.001f)return;
 float lo_x=minimum(a.x,minimum(b.x,c.x)),hi_x=maximum(a.x,maximum(b.x,c.x));
 float lo_y=minimum(a.y,minimum(b.y,c.y)),hi_y=maximum(a.y,maximum(b.y,c.y));
 if(hi_x<0||lo_x>=frame_width||hi_y<0||lo_y>=frame_height)return;
 job.first=sample_after(lo_y,frame_height);
 job.last=sample_after(hi_y,frame_height);
 if(job.first==job.last)return; /* No sampled scanline can hit this face. */
 if(job.solid && sample_after(lo_x-.001f,frame_width)==sample_after(hi_x+.001f,frame_width))return;
 if(map_collect){
  if(map_job_count==map_job_capacity){
   size_t capacity=map_job_capacity?map_job_capacity*2:8192;
   MapRasterJob *jobs=realloc(map_jobs,capacity*sizeof *jobs);
   if(jobs){map_jobs=jobs;map_job_capacity=capacity;}
   else map_work_finish(); /* Draw previous jobs before writing later triangles. */
  }
  if(map_collect){
   map_jobs[map_job_count++]=job;
   int work=8+(int)(minimum(frame_width,hi_x)-maximum(0,lo_x));
   map_row_work[job.first]+=work;
   map_row_work[job.last]-=work;
   map_total_work+=(Sint64)work*(job.last-job.first);
   return;
  }
 }
 map_run_job(&job,0,frame_height);
}
static void map_raster_projected(Vec3 a,Vec3 b,Vec3 c,Vec3 ca,Vec3 cb,Vec3 cc,bool two_sided){
 submit_raster_job((MapRasterJob){.a=a,.b=b,.c=c,.fill.shade={ca,cb,cc},.two_sided=two_sided});
}
static void map_workers_destroy(void){
 map_workers_stop=true;
 for(int i=0;i<map_worker_count;i++)SDL_SemPost(map_workers[i].start);
 for(int i=0;i<map_worker_count;i++){SDL_WaitThread(map_workers[i].thread,NULL);SDL_DestroySemaphore(map_workers[i].start);SDL_DestroySemaphore(map_workers[i].done);map_workers[i]=(MapWorker){0};}
 free(map_jobs);map_jobs=NULL;map_job_capacity=map_job_count=0;map_worker_count=0;
 free(map_band_jobs);map_band_jobs=NULL;map_band_capacity=0;
 map_workers_stop=map_workers_tried=map_collect=map_serial=false;
}
