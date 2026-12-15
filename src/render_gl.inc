/* OpenGL 2.1 rendering on the SDL OpenGL renderer's context. Render into a
 * texture with its own depth buffer, then restore SDL's state for the UI. */
#include <SDL_opengl.h>

typedef struct {
    float x,y,z,w;
    Uint8 color[4];
} GpuVertex;

#define GL_FUNCTIONS(X) \
    X(PFNGLGENBUFFERSPROC,GenBuffers) X(PFNGLBINDBUFFERPROC,BindBuffer) \
    X(PFNGLBUFFERDATAPROC,BufferData) X(PFNGLBUFFERSUBDATAPROC,BufferSubData) X(PFNGLDELETEBUFFERSPROC,DeleteBuffers) \
    X(PFNGLCREATESHADERPROC,CreateShader) X(PFNGLSHADERSOURCEPROC,ShaderSource) \
    X(PFNGLCOMPILESHADERPROC,CompileShader) X(PFNGLGETSHADERIVPROC,GetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC,GetShaderInfoLog) X(PFNGLDELETESHADERPROC,DeleteShader) \
    X(PFNGLCREATEPROGRAMPROC,CreateProgram) X(PFNGLATTACHSHADERPROC,AttachShader) \
    X(PFNGLBINDATTRIBLOCATIONPROC,BindAttribLocation) X(PFNGLLINKPROGRAMPROC,LinkProgram) \
    X(PFNGLGETPROGRAMIVPROC,GetProgramiv) X(PFNGLGETPROGRAMINFOLOGPROC,GetProgramInfoLog) \
    X(PFNGLUSEPROGRAMPROC,UseProgram) X(PFNGLDELETEPROGRAMPROC,DeleteProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC,GetUniformLocation) X(PFNGLUNIFORM1FPROC,Uniform1f) \
    X(PFNGLUNIFORM3FPROC,Uniform3f) X(PFNGLENABLEVERTEXATTRIBARRAYPROC,EnableVertexAttribArray) \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC,DisableVertexAttribArray) X(PFNGLVERTEXATTRIBPOINTERPROC,VertexAttribPointer) \
    X(PFNGLGENFRAMEBUFFERSPROC,GenFramebuffers) X(PFNGLBINDFRAMEBUFFERPROC,BindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC,FramebufferTexture2D) X(PFNGLCHECKFRAMEBUFFERSTATUSPROC,CheckFramebufferStatus) \
    X(PFNGLDELETEFRAMEBUFFERSPROC,DeleteFramebuffers) X(PFNGLGENRENDERBUFFERSPROC,GenRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC,BindRenderbuffer) X(PFNGLRENDERBUFFERSTORAGEPROC,RenderbufferStorage) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC,FramebufferRenderbuffer) X(PFNGLDELETERENDERBUFFERSPROC,DeleteRenderbuffers)

typedef const GLubyte *(APIENTRYP GameGLGetString)(GLenum);
typedef void (APIENTRYP GameGLGetInteger)(GLenum,GLint *);
typedef void (APIENTRYP GameGLMask)(GLbitfield);
typedef void (APIENTRYP GameGLVoid)(void);
typedef void (APIENTRYP GameGLEnum)(GLenum);
typedef void (APIENTRYP GameGLViewport)(GLint,GLint,GLsizei,GLsizei);
typedef void (APIENTRYP GameGLColor)(GLclampf,GLclampf,GLclampf,GLclampf);
typedef void (APIENTRYP GameGLDepth)(GLclampd);
typedef void (APIENTRYP GameGLBoolean)(GLboolean);
typedef void (APIENTRYP GameGLDraw)(GLenum,GLint,GLsizei);
#define GL_BASE(X) \
    X(GameGLGetString,GetString) X(GameGLGetInteger,GetIntegerv) \
    X(GameGLMask,PushAttrib) X(GameGLMask,PushClientAttrib) \
    X(GameGLVoid,PopAttrib) X(GameGLVoid,PopClientAttrib) \
    X(GameGLEnum,Enable) X(GameGLEnum,Disable) X(GameGLEnum,FrontFace) X(GameGLEnum,DepthFunc) \
    X(GameGLViewport,Viewport) X(GameGLColor,ClearColor) X(GameGLDepth,ClearDepth) \
    X(GameGLBoolean,DepthMask) X(GameGLMask,Clear) X(GameGLDraw,DrawArrays)

static struct {
#define GL_MEMBER(type, name) type name;
    GL_FUNCTIONS(GL_MEMBER)
    GL_BASE(GL_MEMBER)
#undef GL_MEMBER
    bool available,drawing;
    GLuint map_program,flat_program,map_buffer,stream_buffer,fbo,depth;
    SDL_Texture *target;
    GLint saved_fbo,saved_depth,saved_buffer,saved_program;
    GLint map_eye,map_forward;
    int map_triangles;
    size_t map_uploaded,map_size;
    GpuVertex *vertices;
    size_t count,capacity;
} gpu;

static const char map_vertex_source[]=
    "#version 120\n"
    "attribute vec3 Position, Normal, Base, Emission;\n"
    "attribute vec4 Surface; attribute vec2 CoatSide;\n"
    "uniform vec3 Eye, Forward;\n"
    "varying vec3 normal, base, emission, eyeDir;\n"
    "varying vec4 surface; varying vec2 coatSide;\n"
    "void main(){\n"
    " vec3 p=Position-Eye;\n"
    " p=vec3(p.x*Forward.z-p.z*Forward.x,p.y,p.x*Forward.x+p.z*Forward.z);\n"
    " float d=6.4+0.8660254*p.z-0.5*p.y;\n"
    " gl_Position=vec4(1360.0/880.0*p.x,-1360.0/480.0*(0.5*p.z+0.8660254*p.y),d-0.4,d);\n"
    " normal=Normal; base=Base; emission=Emission; surface=Surface; coatSide=CoatSide;\n"
    " eyeDir=Eye+vec3(0,3.2,0)-5.5425626*Forward-Position;\n"
    "}\n";
static const char map_fragment_source[]=
    "#version 120\n"
    "varying vec3 normal, base, emission, eyeDir;\n"
    "varying vec4 surface; varying vec2 coatSide;\n"
    "void main(){\n"
    " if(!gl_FrontFacing&&coatSide.y<0.5)discard;\n"
    " vec3 n=length(normal)>0.0?normalize(normal):vec3(0,1,0);\n"
    " vec3 light=normalize(vec3(-0.4,0.8,-0.6));\n"
    " vec3 view=normalize(eyeDir);\n"
    " if(coatSide.y>0.5&&dot(n,view)<0.0)n=-n;\n"
    " float diffuse=max(0.0,dot(n,light)),rough=max(0.04,surface.y);\n"
    " float highlight=max(0.0,dot(n,normalize(light+view)));\n"
    " float spec=pow(highlight,min(256.0,2.0/(rough*rough)));\n"
    " float coatRough=max(0.04,coatSide.x);\n"
    " float coat=surface.w*pow(highlight,min(512.0,2.0/(coatRough*coatRough)));\n"
    " vec3 linear=clamp(base*(0.5+0.5*diffuse*(1.0-surface.x))+\n"
    "       diffuse*(mix(vec3(0.04*surface.z),base,surface.x)*spec*0.6+0.12*coat)+emission,0.0,1.0);\n"
    " vec3 lit;\n"
    " for(int i=0;i<3;i++)lit[i]=linear[i]<=0.0031308?12.92*linear[i]:1.055*pow(linear[i],1.0/2.4)-0.055;\n"
    " gl_FragColor=vec4(lit,1.0);\n"
    "}\n";
static const char flat_vertex_source[]=
    "#version 120\n"
    "attribute vec4 Position, Color; varying vec4 shade;\n"
    "void main(){gl_Position=Position;shade=Color;}\n";
static const char flat_fragment_source[]=
    "#version 120\n"
    "varying vec4 shade;void main(){gl_FragColor=shade;}\n";

static GLuint gpu_compile(GLenum kind,const char *source){
    GLuint shader=gpu.CreateShader(kind);
    const GLchar *text=source;
    gpu.ShaderSource(shader,1,&text,NULL);
    gpu.CompileShader(shader);
    GLint success=0;
    gpu.GetShaderiv(shader,GL_COMPILE_STATUS,&success);
    if(!success){
        char error[512];
        gpu.GetShaderInfoLog(shader,sizeof error,NULL,error);
        SDL_Log("OpenGL shader: %s",error);
        gpu.DeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLuint gpu_program(const char *vertex,const char *fragment,
                          const char *const attributes[],int count){
    GLuint vs=gpu_compile(GL_VERTEX_SHADER,vertex),fs=gpu_compile(GL_FRAGMENT_SHADER,fragment);
    GLuint program=0;
    if(vs && fs){
        program=gpu.CreateProgram();
        gpu.AttachShader(program,vs);gpu.AttachShader(program,fs);
        for(int i=0;i<count;i++)gpu.BindAttribLocation(program,(GLuint)i,attributes[i]);
        gpu.LinkProgram(program);
        GLint success=0;
        gpu.GetProgramiv(program,GL_LINK_STATUS,&success);
        if(!success){
            char error[512];
            gpu.GetProgramInfoLog(program,sizeof error,NULL,error);
            SDL_Log("OpenGL program: %s",error);
            gpu.DeleteProgram(program);
            program=0;
        }
    }
    if(vs)gpu.DeleteShader(vs);
    if(fs)gpu.DeleteShader(fs);
    return program;
}

static void gpu_init(SDL_Renderer *renderer){
    SDL_RendererInfo info;
    if(SDL_GetRendererInfo(renderer,&info)!=0 || strcmp(info.name,"opengl"))return;
#define GAME_GL_LOAD(type, name) do { \
        void *address=SDL_GL_GetProcAddress("gl" #name); \
        if(!address)address=SDL_GL_GetProcAddress("gl" #name "EXT"); \
        if(!address){SDL_Log("OpenGL 3D unavailable (gl%s); using CPU drawing",#name);return;} \
        _Static_assert(sizeof(gpu.name)==sizeof(address),"OpenGL pointer size"); \
        memcpy(&gpu.name,&address,sizeof address); \
    } while(0);
    GL_BASE(GAME_GL_LOAD)
    GL_FUNCTIONS(GAME_GL_LOAD)
#undef GAME_GL_LOAD
    const char *map_attributes[]={"Position","Normal","Base","Emission","Surface","CoatSide"};
    const char *flat_attributes[]={"Position","Color"};
    gpu.map_program=gpu_program(map_vertex_source,map_fragment_source,map_attributes,6);
    gpu.flat_program=gpu_program(flat_vertex_source,flat_fragment_source,flat_attributes,2);
    if(!gpu.map_program || !gpu.flat_program)return;
    gpu.map_eye=gpu.GetUniformLocation(gpu.map_program,"Eye");
    gpu.map_forward=gpu.GetUniformLocation(gpu.map_program,"Forward");
    gpu.GenBuffers(1,&gpu.stream_buffer);
    gpu.GenFramebuffers(1,&gpu.fbo);
    gpu.GenRenderbuffers(1,&gpu.depth);
    gpu.available=gpu.stream_buffer && gpu.fbo && gpu.depth;
    if(gpu.available)SDL_Log("OpenGL 3D: %s (OpenGL %s)",
                             gpu.GetString(GL_RENDERER),gpu.GetString(GL_VERSION));
}

static MapBatch *gpu_batches;
static int gpu_batch_count;

static void gpu_release_stage(void){
    if(gpu.map_buffer)gpu.DeleteBuffers(1,&gpu.map_buffer);
    gpu.map_buffer=0;
    gpu.map_triangles=0;
    gpu.map_uploaded=gpu.map_size=0;
    free(gpu_batches);
    gpu_batches=NULL;
    gpu_batch_count=0;
}

static void gpu_end(void){
    gpu.UseProgram((GLuint)gpu.saved_program);
    gpu.BindBuffer(GL_ARRAY_BUFFER,(GLuint)gpu.saved_buffer);
    gpu.BindFramebuffer(GL_FRAMEBUFFER,(GLuint)gpu.saved_fbo);
    gpu.BindRenderbuffer(GL_RENDERBUFFER,(GLuint)gpu.saved_depth);
    gpu.PopClientAttrib();
    gpu.PopAttrib();
    gpu.drawing=false;
}

static void gpu_destroy(void){
    gpu_release_stage();
    if(gpu.stream_buffer)gpu.DeleteBuffers(1,&gpu.stream_buffer);
    if(gpu.depth)gpu.DeleteRenderbuffers(1,&gpu.depth);
    if(gpu.fbo)gpu.DeleteFramebuffers(1,&gpu.fbo);
    if(gpu.map_program)gpu.DeleteProgram(gpu.map_program);
    if(gpu.flat_program)gpu.DeleteProgram(gpu.flat_program);
    free(gpu.vertices);
    memset(&gpu,0,sizeof gpu);
}

static bool gpu_begin(SDL_Renderer *renderer,SDL_Texture *texture,int width,int height){
    if(!gpu.available)return false;
#if SDL_VERSION_ATLEAST(2,0,10)
    if(SDL_RenderFlush(renderer)!=0)return false;
#else
    /* SDL versions before render batching draw each SDL command immediately. */
    (void)renderer;
#endif
    gpu.PushAttrib(GL_ALL_ATTRIB_BITS);
    gpu.PushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    gpu.GetIntegerv(GL_FRAMEBUFFER_BINDING,&gpu.saved_fbo);
    gpu.GetIntegerv(GL_RENDERBUFFER_BINDING,&gpu.saved_depth);
    gpu.GetIntegerv(GL_ARRAY_BUFFER_BINDING,&gpu.saved_buffer);
    gpu.GetIntegerv(GL_CURRENT_PROGRAM,&gpu.saved_program);
    if(gpu.target!=texture){
        GLint object=0;
        GLenum texture_target=GL_TEXTURE_2D;
        float texture_u=0,texture_v=0;
        if(SDL_GL_BindTexture(texture,&texture_u,&texture_v)==0){
            if(texture_u>1 || texture_v>1)texture_target=GL_TEXTURE_RECTANGLE_ARB;
            gpu.GetIntegerv(texture_target==GL_TEXTURE_2D?GL_TEXTURE_BINDING_2D:
                           GL_TEXTURE_BINDING_RECTANGLE_ARB,&object);
            SDL_GL_UnbindTexture(texture);
        }
        gpu.BindFramebuffer(GL_FRAMEBUFFER,gpu.fbo);
        gpu.BindRenderbuffer(GL_RENDERBUFFER,gpu.depth);
        gpu.RenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,width,height);
        gpu.FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,texture_target,(GLuint)object,0);
        gpu.FramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,gpu.depth);
        if(!object || gpu.CheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){
            SDL_Log("OpenGL frame buffer unavailable; using the SDL software 3D path");
            gpu_end();
            gpu.available=false;
            return false;
        }
        gpu.target=texture;
    }
    gpu.BindFramebuffer(GL_FRAMEBUFFER,gpu.fbo);
    gpu.Viewport(0,0,width,height);
    gpu.Disable(GL_SCISSOR_TEST);gpu.Disable(GL_BLEND);gpu.Disable(GL_CULL_FACE);
    gpu.Disable(GL_DITHER);
    gpu.Enable(GL_DEPTH_TEST);gpu.DepthFunc(GL_LESS);gpu.DepthMask(GL_TRUE);
    gpu.FrontFace(GL_CW);
    gpu.ClearDepth(1);
    gpu.count=0;
    gpu.drawing=true;
    return true;
}

static void gpu_clear(Uint32 color){
    gpu.ClearColor(((color>>16)&255)/255.0f,((color>>8)&255)/255.0f,(color&255)/255.0f,1);
    gpu.Clear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
}

static void gpu_vertex_format(GLuint index,GLint count,GLenum type,GLboolean normalized,
                              size_t stride,size_t offset){
    gpu.EnableVertexAttribArray(index);
    gpu.VertexAttribPointer(index,count,type,normalized,(GLsizei)stride,(const void *)(uintptr_t)offset);
}

static void gpu_flush_triangles(void){
    if(!gpu.count)return;
    gpu.UseProgram(gpu.flat_program);
    gpu.BindBuffer(GL_ARRAY_BUFFER,gpu.stream_buffer);
    gpu.BufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(gpu.count*sizeof *gpu.vertices),gpu.vertices,GL_STREAM_DRAW);
    gpu_vertex_format(0,4,GL_FLOAT,GL_FALSE,sizeof(GpuVertex),offsetof(GpuVertex,x));
    gpu_vertex_format(1,4,GL_UNSIGNED_BYTE,GL_TRUE,sizeof(GpuVertex),offsetof(GpuVertex,color));
    gpu.DrawArrays(GL_TRIANGLES,0,(GLsizei)gpu.count);
    gpu.DisableVertexAttribArray(0);gpu.DisableVertexAttribArray(1);
    gpu.count=0;
}

static void gpu_shaded_triangle(Vec3 a,Vec3 b,Vec3 c,unsigned ca,unsigned cb,unsigned cc){
    if(a.z<.2f || b.z<.2f || c.z<.2f || edge(a,b,c.x,c.y)<.001f)return;
    /* Preserve a conservative margin for OpenGL subpixel edge rounding. */
    const float guard=.0625f;
    float lo=minimum(a.x,minimum(b.x,c.x)),hi=maximum(a.x,maximum(b.x,c.x));
    if(sample_after(lo-guard,frame_width)==sample_after(hi+guard,frame_width))return;
    lo=minimum(a.y,minimum(b.y,c.y));hi=maximum(a.y,maximum(b.y,c.y));
    if(sample_after(lo-guard,frame_height)==sample_after(hi+guard,frame_height))return;
    if(gpu.count+3>gpu.capacity){
        size_t capacity=gpu.capacity?gpu.capacity*2:49152;
        GpuVertex *vertices=realloc(gpu.vertices,capacity*sizeof *vertices);
        if(vertices){gpu.vertices=vertices;gpu.capacity=capacity;}
        else{gpu_flush_triangles();if(!gpu.capacity)return;}
    }
    Vec3 points[]={a,b,c};
    unsigned colors[]={ca,cb,cc};
    for(int i=0;i<3;i++){
        Vec3 p=points[i];
        unsigned color=colors[i];
        gpu.vertices[gpu.count++]=(GpuVertex){
            (2*p.x/frame_width-1)*p.z,(2*p.y/frame_height-1)*p.z,p.z-.4f,p.z,
            {(Uint8)(color>>16),(Uint8)(color>>8),(Uint8)color,255},
        };
    }
}
static void gpu_triangle(Vec3 a,Vec3 b,Vec3 c,unsigned color){
    gpu_shaded_triangle(a,b,c,color,color,color);
}

typedef struct {
    Vec3 position,normal,base,emission;
    float surface[4],coat_side[2];
} GpuMapVertex;

static GpuMapVertex *gpu_map_data;
static GpuMapVertex *gpu_build_map_vertices(const MapModel *model,MapBatch **bounds,int *count){
    enum { FACES_PER_BATCH=256 };
    size_t vertices=(size_t)model->count*3;
    GpuMapVertex *data=malloc(vertices*sizeof *data);
    if(!data)return NULL;
    int batches=(model->count+FACES_PER_BATCH-1)/FACES_PER_BATCH;
    MapBatch *ranges=calloc((size_t)batches,sizeof *ranges);
    for(int i=0;i<model->count;i++){
        const MapTriangle *face=&model->triangles[i];
        MapBatch *range=ranges?&ranges[i/FACES_PER_BATCH]:NULL;
        if(range && range->count++==0)range->low=range->high=face->v[0];
        for(int v=0;v<3;v++){
            data[i*3+v]=(GpuMapVertex){
            face->v[v],face->n[v],{face->base[0],face->base[1],face->base[2]},
            {face->emission[0],face->emission[1],face->emission[2]},
            {face->metallic,face->roughness,face->specular,face->clearcoat},
            {face->coat_roughness,(float)(face->double_sided!=0)},
            };
            if(range){
                Vec3 p=face->v[v];
                range->low=(Vec3){fminf(range->low.x,p.x),fminf(range->low.y,p.y),fminf(range->low.z,p.z)};
                range->high=(Vec3){fmaxf(range->high.x,p.x),fmaxf(range->high.y,p.y),fmaxf(range->high.z,p.z)};
            }
        }
    }
    *bounds=ranges;
    *count=ranges?batches:0;
    return data;
}

static bool gpu_upload_map(void){
    if(!gpu.map_buffer){
        if(!gpu_map_data)return false;
        gpu.GenBuffers(1,&gpu.map_buffer);
        if(!gpu.map_buffer)return false;
        gpu.BindBuffer(GL_ARRAY_BUFFER,gpu.map_buffer);
        gpu.map_size=(size_t)stage_model.count*3*sizeof *gpu_map_data;
        gpu.BufferData(GL_ARRAY_BUFFER,(GLsizeiptr)gpu.map_size,NULL,GL_STATIC_DRAW);
        gpu.map_triangles=stage_model.count;
    }
    if(gpu.map_uploaded<gpu.map_size){
        size_t left=gpu.map_size-gpu.map_uploaded;
        const size_t limit=4*1024*1024;
        size_t part=left<limit?left:limit;
        gpu.BindBuffer(GL_ARRAY_BUFFER,gpu.map_buffer);
        gpu.BufferSubData(GL_ARRAY_BUFFER,(GLintptr)gpu.map_uploaded,(GLsizeiptr)part,
                          (const Uint8 *)gpu_map_data+gpu.map_uploaded);
        gpu.map_uploaded+=part;
        if(gpu.map_uploaded<gpu.map_size)return false;
        free(gpu_map_data);gpu_map_data=NULL;
    }
    return true;
}

static bool gpu_draw_map(void){
    if(!gpu_upload_map())return false;
    gpu.UseProgram(gpu.map_program);
    gpu.Uniform3f(gpu.map_eye,camera_x,camera_y+1.3f,camera_z);
    Vec3 forward=board_forward();
    gpu.Uniform3f(gpu.map_forward,forward.x,0,forward.z);
    gpu.BindBuffer(GL_ARRAY_BUFFER,gpu.map_buffer);
    gpu_vertex_format(0,3,GL_FLOAT,GL_FALSE,sizeof(GpuMapVertex),offsetof(GpuMapVertex,position));
    gpu_vertex_format(1,3,GL_FLOAT,GL_FALSE,sizeof(GpuMapVertex),offsetof(GpuMapVertex,normal));
    gpu_vertex_format(2,3,GL_FLOAT,GL_FALSE,sizeof(GpuMapVertex),offsetof(GpuMapVertex,base));
    gpu_vertex_format(3,3,GL_FLOAT,GL_FALSE,sizeof(GpuMapVertex),offsetof(GpuMapVertex,emission));
    gpu_vertex_format(4,4,GL_FLOAT,GL_FALSE,sizeof(GpuMapVertex),offsetof(GpuMapVertex,surface));
    gpu_vertex_format(5,2,GL_FLOAT,GL_FALSE,sizeof(GpuMapVertex),offsetof(GpuMapVertex,coat_side));
    if(map_culling && gpu_batches){
        int first=0;
        for(int i=0;i<gpu_batch_count;i++){
            const MapBatch *batch=&gpu_batches[i];
            if(map_batch_visible(batch))gpu.DrawArrays(GL_TRIANGLES,first,batch->count*3);
            first+=batch->count*3;
        }
    }else gpu.DrawArrays(GL_TRIANGLES,0,gpu.map_triangles*3);
    for(GLuint i=0;i<6;i++)gpu.DisableVertexAttribArray(i);
    return true;
}
