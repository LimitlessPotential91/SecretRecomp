// SPDX-License-Identifier: GPL-3.0-or-later
// Part of gx_recipes.c. The title-local recipes are portable shader inputs,
// distinct from the device-specific compiled snapshot.
static int valid_recipe(const GxRecipe *r) {
    const TevKey *t=&r->tev;
    if (!pc_valid_state(&r->state) || t->stages>MAX_STAGES || t->alpha_first>7 ||
        t->alpha_second>7 || t->alpha_logic>3) return 0;
    for (unsigned i=0;i<t->stages;i++) {
        const TevStage *s=&t->stage[i];
        if (s->map>=MAX_TEXTURE_MAPS || s->coordinate>=MAX_TEXTURE_MAPS ||
            s->color_target>3 || s->alpha_target>3 || s->color_bias>3 || s->alpha_bias>3 ||
            s->color_scale>3 || s->alpha_scale>3 || s->indirect_fetch>=TEV_INDIRECT_SOURCES ||
            s->indirect_matrix>TEV_INDIRECT_MATRICES || s->indirect_format>3 ||
            s->konst_color>31 || s->konst_alpha>31 || s->wrap_s>7 || s->wrap_t>7) return 0;
        for (int j=0;j<4;j++) if (s->color_in[j]>15 || s->alpha_in[j]>7) return 0;
    }
    for (int i=0;i<TEV_INDIRECT_SOURCES;i++) {
        const TevIndirectSource *source=&t->indirect_source[i];
        if (source->map>=MAX_TEXTURE_MAPS || source->coordinate>=MAX_TEXTURE_MAPS) return 0;
    }
    return 1;
}

// A completed explicit warm-up can be skipped while the same input file
// and validated device snapshot still exist. Never mark an I/O error ready.
uint64_t pc_recipe_id(void) {
    char path[4096];
    if (!title_data_path("shaders.bin",path,sizeof path)) {
        fprintf(stderr,"shader recipes: cannot access the title data directory\n");
        exit(10);
    }
    FILE *input=fopen(path,"rb");
    if (!input) {
        if (errno==ENOENT) return 1;
        perror(path);
        exit(10);
    }
    uint64_t hash=14695981039346656037ull;
    uint8_t chunk[8192];
    for (size_t n;(n=fread(chunk,1,sizeof chunk,input));)
        for (size_t i=0;i<n;i++) hash=(hash^chunk[i])*1099511628211ull;
    int failed=ferror(input);
    fclose(input);
    if (failed) { fprintf(stderr,"Could not read shader recipes\n"); exit(10); }
    return hash;
}
