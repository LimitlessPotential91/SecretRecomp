// SPDX-License-Identifier: GPL-3.0-or-later
// Included by the pinned Vulkan pipeline unit, after stage_keep. Preserve
// its stage and pipeline tables and its parallel build_many implementation.
// Publish SPIR-V, keys and the matching driver data as one atomic snapshot.
#include "pc_cache.h"
#include "title.h"
#include "cache_build.h"

enum { CACHE_LIMIT=256*1024*1024, MAX_KEYS=16384, SAVE_EVERY_SECONDS=10 };
typedef struct {
    uint64_t version, renderer, game;
    uint32_t high, low, vendor, device, driver, features;
    uint8_t uuid[VK_UUID_SIZE];
} CacheIdentity;
typedef struct {
    CacheIdentity id;
    uint64_t recipes, payload_hash, driver_hash;
    uint32_t payload_bytes, driver_bytes;
} CacheHeader;
// A nonzero hash precedes a stage. Zero precedes a pipeline key.
// The byte stream is copied with memcpy, including unaligned records.
typedef struct { uint64_t hash; uint32_t bytes, reserved; } CacheRecord;
static CacheHeader identity;
static char cache_path[4096];
static uint8_t *records;
static size_t used_bytes, capacity;
static int dirty, cache_failed, current_snapshot;
static pthread_mutex_t records_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t save_lock=PTHREAD_MUTEX_INITIALIZER;
static int build_many(PipelineKey *keys, int count, int write_down);

static void cache_error(const char *reason) {
    fprintf(stderr,"shader cache: %s (%s)\n",reason,cache_path);
    if (pc_warming) exit(10);
}

static void remember(uint64_t hash,const void *data,uint32_t bytes) {
    if (!cache_path[0]) return;
    CacheRecord record={hash,bytes,0};
    pthread_mutex_lock(&records_lock);
    size_t end=used_bytes+sizeof record+bytes;
    if (end>capacity && !cache_failed) {
        size_t size=end<=CACHE_LIMIT/2?end*2:CACHE_LIMIT;
        uint8_t *more=end<=size?realloc(records,size):NULL;
        if (more) { records=more; capacity=size; }
        else {
            cache_failed=1;
            cache_error("cannot grow snapshot, continuing without saving");
        }
    }
    if (!cache_failed) {
        memcpy(records+used_bytes,&record,sizeof record);
        memcpy(records+used_bytes+sizeof record,data,bytes);
        used_bytes=end;
        dirty=1;
    }
    pthread_mutex_unlock(&records_lock);
}

// The saver copies the stream under a short lock. No disk or driver calls
// are made with that lock held, even when compiling the first scene.
void gx_vulkan_save_cache(void) {
    if (!cache_path[0]) return;
    pthread_mutex_lock(&save_lock);
    pthread_mutex_lock(&records_lock);
    if (!dirty || cache_failed) {
        pthread_mutex_unlock(&records_lock);
        pthread_mutex_unlock(&save_lock);
        return;
    }
    CacheHeader header=identity;
    header.payload_bytes=(uint32_t)used_bytes;
    uint8_t *snapshot=malloc(used_bytes);
    if (snapshot) memcpy(snapshot,records,used_bytes);
    dirty=0;
    pthread_mutex_unlock(&records_lock);

    size_t bytes=0;
    void *data=NULL;
    int ok=snapshot && vkGetPipelineCacheData(vk.device,pipeline_cache,&bytes,NULL)==VK_SUCCESS &&
        bytes && bytes<=CACHE_LIMIT && (data=malloc(bytes)) &&
        vkGetPipelineCacheData(vk.device,pipeline_cache,&bytes,data)==VK_SUCCESS;
    if (ok) {
        header.driver_bytes=(uint32_t)bytes;
        header.driver_hash=hash_text(data,bytes);
        header.payload_hash=hash_text((char *)snapshot,header.payload_bytes);
        char tmp[sizeof cache_path+40];
        snprintf(tmp,sizeof tmp,"%s.%lu.tmp",cache_path,(unsigned long)getpid());
        FILE *file=fopen(tmp,"wb");
        ok=file && fwrite(&header,sizeof header,1,file)==1 &&
           fwrite(snapshot,1,header.payload_bytes,file)==header.payload_bytes &&
           fwrite(data,1,bytes,file)==bytes;
        if (file && fclose(file)) ok=0;
        if (ok) ok=!rename(tmp,cache_path);
        if (!ok) remove(tmp);
    }
    free(snapshot);
    free(data);
    if (!ok) {
        pthread_mutex_lock(&records_lock);
        dirty=1;
        pthread_mutex_unlock(&records_lock);
        cache_error("could not save Vulkan snapshot, previous cache retained");
    }
    pthread_mutex_unlock(&save_lock);
}

static void *keep_saving(void *unused) {
    (void)unused;
    for (;;) {
        sleep(SAVE_EVERY_SECONDS);
        gx_vulkan_save_cache();
    }
    return NULL;
}

static int valid_records(const uint8_t *p,size_t size) {
    unsigned keys=0,modules=0;
    for (size_t at=0;at<size;) {
        CacheRecord record;
        if (size-at<sizeof record) return 0;
        memcpy(&record,p+at,sizeof record);
        at+=sizeof record;
        if (record.bytes>size-at) return 0;
        if (record.hash) {
            uint32_t magic;
            if (++modules>2*MAX_KEYS || record.bytes<20 || record.bytes%4 || record.bytes>16*1024*1024) return 0;
            memcpy(&magic,p+at,4);
            if (magic!=0x07230203) return 0;
        } else {
            PipelineKey key;
            if (++keys>MAX_KEYS || record.bytes!=sizeof key) return 0;
            memcpy(&key,p+at,sizeof key);
            if (!pc_valid_state(&key.state)) return 0;
        }
        at+=record.bytes;
    }
    return 1;
}

static void *open_cache(size_t *driver_bytes) {
    const char *dir=getenv("WII_RECOMP_SHADER_CACHE"),*off=getenv("WII_RECOMP_NO_SHADER_CACHE");
    if (!dir || !*dir || !title || (off && *off && strcmp(off,"0"))) {
        if (pc_warming) cache_error("caching disabled or game unavailable");
        return NULL;
    }
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(vk.physical,&p);
    CacheIdentity *id=&identity.id;
    id->version=1;
    id->renderer=PC_RENDERER_ID;
    id->game=title->program_check;
    id->high=title->title_high;
    id->low=title->title_low;
    id->vendor=p.vendorID;
    id->device=p.deviceID;
    id->driver=p.driverVersion;
    id->features=vk.dual_source | (vk.bounding_box<<1) | (!!vk.push_descriptors<<2);
    memcpy(id->uuid,p.pipelineCacheUUID,sizeof id->uuid);
    if ((mkdir(dir,0755) && errno!=EEXIST) ||
        snprintf(cache_path,sizeof cache_path,"%s/vulkan-%016llx.bin",dir,
                 (unsigned long long)hash_text((const char *)id,sizeof *id))>=(int)sizeof cache_path) {
        cache_path[0]=0;
        cache_error("cannot create Vulkan cache directory");
        return NULL;
    }
    if (pc_warming) identity.recipes=pc_recipe_id();
    FILE *file=fopen(cache_path,"rb");
    if (!file) return NULL;
    CacheHeader h;
    void *driver=NULL;
    int ok=fread(&h,sizeof h,1,file)==1 && !memcmp(id,&h.id,sizeof *id) &&
        h.payload_bytes && h.payload_bytes<=CACHE_LIMIT &&
        h.driver_bytes>=sizeof(VkPipelineCacheHeaderVersionOne) && h.driver_bytes<=CACHE_LIMIT &&
        (records=malloc(h.payload_bytes)) && (driver=malloc(h.driver_bytes)) &&
        fread(records,1,h.payload_bytes,file)==h.payload_bytes &&
        fread(driver,1,h.driver_bytes,file)==h.driver_bytes && fgetc(file)==EOF &&
        h.payload_hash==hash_text((char *)records,h.payload_bytes) &&
        h.driver_hash==hash_text(driver,h.driver_bytes) && valid_records(records,h.payload_bytes);
    fclose(file);
    if (ok) {
        VkPipelineCacheHeaderVersionOne v;
        memcpy(&v,driver,sizeof v);
        ok=v.headerSize==sizeof v && v.headerVersion==VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
           v.vendorID==id->vendor && v.deviceID==id->device &&
           !memcmp(v.pipelineCacheUUID,id->uuid,sizeof id->uuid);
    }
    if (!ok) {
        fprintf(stderr,"shader cache: ignoring damaged or incompatible snapshot %s\n",cache_path);
        free(records); records=NULL;
        free(driver);
        return NULL;
    }
    used_bytes=capacity=h.payload_bytes;
    *driver_bytes=h.driver_bytes;
    current_snapshot=pc_warming && identity.recipes && h.recipes==identity.recipes;
    return driver;
}

static void load_cache(void) {
    if (cache_path[0] && !pc_warming) {
        atexit(gx_vulkan_save_cache);
        pthread_t saver;
        if (!pthread_create(&saver,NULL,keep_saving,NULL)) pthread_detach(saver);
    }
    if (!used_bytes) return;
    double start=seconds_now();
    PipelineKey *keys=malloc(MAX_KEYS*sizeof *keys);
    if (!keys) { cache_error("cannot allocate pipeline keys"); return; }
    int count=0;
    for (size_t at=0;at<used_bytes;) {
        CacheRecord r;
        memcpy(&r,records+at,sizeof r);
        at+=sizeof r;
        if (r.hash) {
            if (!stage_find(r.hash)) stage_keep(r.hash,(const uint32_t *)(records+at),r.bytes);
        } else {
            memcpy(&keys[count],records+at,sizeof *keys);
            if (stage_find(keys[count].vertex) && stage_find(keys[count].fragment)) count++;
        }
        at+=r.bytes;
    }
    build_many(keys,count,0);
    free(keys);
    fprintf(stderr,"shader cache: %u stages and %u pipelines ready in %.0f ms\n",
            stage_count,pipeline_count,(seconds_now()-start)*1000);
}

int pc_finish_cache(void) {
    pc_progress("saving",0,1);
    dirty=1;
    gx_vulkan_save_cache();
    pc_progress("ready",stage_count,pipeline_count);
    return 0;
}
