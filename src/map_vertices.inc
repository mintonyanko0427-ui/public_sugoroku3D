/* Share only bit-identical positions. Normals, materials and face order
 * still belong to each original triangle corner. */
typedef struct {
    Vec3 screen;
    Uint32 frame;
} MapProjectedVertex;

static Uint32 *map_vertex_indices;
static MapProjectedVertex *map_projected_vertices;
static size_t map_vertex_count;
static Uint32 map_projection_frame;

static void free_map_vertices(void) {
    free(map_vertex_indices);
    free(map_projected_vertices);
    map_vertex_indices = NULL;
    map_projected_vertices = NULL;
    map_vertex_count = 0;
    map_projection_frame = 0;
}

static Uint32 map_vertex_hash(const Vec3 *position) {
    Uint32 bits[3];
    memcpy(bits, position, sizeof bits);
    Uint32 hash = bits[0] * 0x9e3779b1u ^ bits[1] * 0x85ebca77u ^ bits[2] * 0xc2b2ae3du;
    hash ^= hash >> 16;
    hash *= 0x7feb352du;
    return hash ^ (hash >> 15);
}

static void build_map_vertices(void) {
    size_t corners = (size_t)stage_model.count * 3;
    size_t capacity = 1;
    while (capacity < corners * 2) capacity *= 2;
    Uint32 *slots = calloc(capacity, sizeof *slots);
    Uint32 *indices = malloc(corners * sizeof *indices);
    if (!slots || !indices) {
        free(slots);
        free(indices);
        return;
    }

    size_t unique = 0;
    for (size_t i = 0; i < corners; i++) {
        const Vec3 *position = &stage_model.triangles[i / 3].v[i % 3];
        size_t slot = map_vertex_hash(position) & (capacity - 1);
        while (slots[slot]) {
            size_t previous = slots[slot] - 1;
            const Vec3 *other = &stage_model.triangles[previous / 3].v[previous % 3];
            if (memcmp(position, other, sizeof *position) == 0) break;
            slot = (slot + 1) & (capacity - 1);
        }
        if (slots[slot]) {
            indices[i] = indices[slots[slot] - 1];
        } else {
            slots[slot] = (Uint32)(i + 1);
            indices[i] = (Uint32)unique++;
        }
    }
    free(slots);

    map_projected_vertices = calloc(unique, sizeof *map_projected_vertices);
    if (!map_projected_vertices) {
        free(indices);
        return;
    }
    map_vertex_indices = indices;
    map_vertex_count = unique;
}
