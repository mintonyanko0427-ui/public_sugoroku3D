/* IAN1 stores whole poses. IAT1 stores affine groups and fixed-point
 * positions for the few vertices that deform independently. */
#define TIMBER_POSITION_SCALE (1.0f / 16384.0f)
#define TIMBER_PACKED_GROUP_LIMIT 64

static void free_timber(TimberModel *model) {
    free(model->faces);
    free(model->poses);
    free(model->scratch);
    free(model->group_ends);
    free(model->transforms);
    free(model->samples);
    free(model->pose_colors);
    free(model->corner_colors);
    free(model->cloth);
    *model = (TimberModel){0};
}

static bool read_timber_words(SDL_RWops *file, void *buffer, size_t count) {
    if (SDL_RWread(file, buffer, sizeof(Uint32), count) != count) return false;
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
    for (size_t i=0;i<count;i++) {
        Uint8 *at = (Uint8 *)buffer + i*sizeof(Uint32);
        Uint32 word;
        memcpy(&word, at, sizeof word);
        word = SDL_Swap32(word);
        memcpy(at, &word, sizeof word);
    }
#endif
    return true;
}

static bool read_timber_poses(SDL_RWops *file, TimberModel *model, size_t count) {
    if (!count) return true;
    model->poses = malloc(count * sizeof *model->poses);
    if (!model->poses || !read_timber_words(file, model->poses, count*3)) return false;
    for (size_t i=0;i<count;i++) {
        Vec3 v = model->poses[i];
        if (!isfinite(v.x) || !isfinite(v.y) || !isfinite(v.z)) return false;
    }
    return true;
}

static bool read_timber_packed(SDL_RWops *file, TimberModel *model) {
    Uint32 groups, ends[TIMBER_PACKED_GROUP_LIMIT];
    if (!read_timber_words(file, &groups, 1) || groups < 1 ||
        groups > TIMBER_PACKED_GROUP_LIMIT || !read_timber_words(file, ends, groups))
        return false;
    Uint32 previous = 0;
    for (Uint32 i=0;i<groups;i++) {
        if (ends[i] <= previous || ends[i] > (Uint32)model->vertices) return false;
        previous = ends[i];
    }
    model->groups = (int)groups;
    model->rigid_vertices = (int)previous;
    const size_t coefficients = (size_t)model->frames * groups * 12;
    model->group_ends = malloc(groups * sizeof *model->group_ends);
    model->transforms = malloc(coefficients * sizeof *model->transforms);
    if (!model->group_ends || !model->transforms ||
        !read_timber_words(file, model->transforms, coefficients))
        return false;
    memcpy(model->group_ends, ends, groups * sizeof *ends);
    for (size_t i=0;i<coefficients;i++)
        if (!isfinite(model->transforms[i])) return false;
    if (!read_timber_poses(file, model, previous)) return false;

    size_t stride = (size_t)(model->vertices - model->rigid_vertices) * 3;
    if (!stride) return true;
    size_t samples = stride * model->frames;
    model->samples = malloc(samples * sizeof *model->samples);
    if (!model->samples ||
        SDL_RWread(file, model->samples, sizeof *model->samples, samples) != samples)
        return false;
    /* Restore all sampled positions once, before animation starts. */
    for (size_t i=0;i<samples;i++) {
        int value = (Sint16)SDL_SwapLE16((Uint16)model->samples[i]);
        if (i >= stride) value += model->samples[i-stride];
        if (value < INT16_MIN || value > INT16_MAX) return false;
        model->samples[i] = (Sint16)value;
    }
    return true;
}

static bool load_timber(TimberModel *model, const char *name) {
    char path[4096];
    char *base = SDL_GetBasePath();
    snprintf(path, sizeof path, "%sassets/%s", base ? base : "", name);
    SDL_free(base);
    SDL_RWops *file = SDL_RWFromFile(path, "rb");
    if (!file) {
        snprintf(path, sizeof path, "assets/%s", name);
        file = SDL_RWFromFile(path, "rb");
    }
    if (!file) return false;

    char magic[4];
    Uint32 header[4];
    if (SDL_RWread(file, magic, 1, sizeof magic) != sizeof magic ||
        !read_timber_words(file, header, 4)) {
        SDL_RWclose(file);
        return false;
    }
    Uint32 frames = header[0], vertices = header[1], faces = header[2];
    float duration;
    memcpy(&duration, &header[3], sizeof duration);
    bool packed = memcmp(magic, "IAT1", 4) == 0;
    bool animated_colors = memcmp(magic, "IAC1", 4) == 0;
    bool smooth_colors = memcmp(magic, "IAS1", 4) == 0;
    if ((!packed && !animated_colors && !smooth_colors && memcmp(magic, "IAN1", 4)) ||
        frames < 1 || frames > 64 || vertices < 1 || vertices > 1500000 ||
        faces < 1 || faces > 1500000 || !isfinite(duration) || duration <= 0 ||
        sizeof(TimberFace) != 16 || sizeof(Vec3) != 12) {
        SDL_RWclose(file);
        return false;
    }
    TimberModel loaded = {
        .frames = (int)frames, .vertices = (int)vertices,
        .count = (int)faces, .duration = duration,
    };
    loaded.faces = malloc(faces * sizeof *loaded.faces);
    loaded.scratch = malloc(vertices * sizeof *loaded.scratch);
    bool valid = loaded.faces && loaded.scratch &&
                 read_timber_words(file, loaded.faces, (size_t)faces*4);
    for (Uint32 i=0;valid && i<faces;i++) {
        const Uint32 *indices = loaded.faces[i].index;
        valid = indices[0] < vertices && indices[1] < vertices && indices[2] < vertices;
    }
    if (valid) {
        valid = packed ? read_timber_packed(file, &loaded) :
                         read_timber_poses(file, &loaded, (size_t)frames*vertices);
    }
    if (valid && animated_colors) {
        size_t colors = (size_t)frames*faces;
        loaded.pose_colors = malloc(colors*sizeof *loaded.pose_colors);
        valid = loaded.pose_colors && read_timber_words(file, loaded.pose_colors, colors);
    }
    if(valid && smooth_colors){
        size_t colors=(size_t)frames*faces*3;
        loaded.corner_colors=malloc(colors*sizeof *loaded.corner_colors);
        valid=loaded.corner_colors && read_timber_words(file,loaded.corner_colors,colors);
    }
    SDL_RWclose(file);
    if (!valid) {
        free_timber(&loaded);
        return false;
    }
    *model = loaded;
    return true;
}
