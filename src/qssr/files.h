/* Names for the module files our converter makes, for payload.log, and the
   first firmware each can load on. An unknown file is still used. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct qs_file { const char *sha256,*name; uint32_t from; };
static const struct qs_file qs_files[]={
    {"03f12be1f7fa6310abc07b6416fed9548bebe4e3a6bd31ad34bc45c15b5df5d6","converted for 4.03",0},
    {"421bc99ed46e4a329dd9db32480309ba77eb864d8936d9092846914722106033","converted for 7.00 to 11.60",0x7000000},
    {"c70fa5037452c17a2f2b56e81e338f04438fff7c3ee96d3e27d8aac03c0ddf11","converted for 7.00 to 11.60, older converter",0x7000000},
    {"c386a4b246226c14611b22d98c578fe1bbbd2b3a83bd8b1c83ca0485fd84878b","converted for 12.00 or newer",0x12000000},
    {"92e8bb32eb0da5f447e9a79dd5578333123a01e6f1bced77a723b4f591a3e387","converted for 12.00 or newer by another tool",0x12000000},
    {"3e038374368d196c9bc42cc0167e80a63f29d4413d7110e4233b3bfb3ae25a18","the original, not converted",0x12000000},
};

static void qs_hex(const uint8_t digest[32],char out[65]) {
    static const char hex[]="0123456789abcdef";
    for (unsigned i=0;i<32;i++) {
        out[2*i]=hex[digest[i]>>4];
        out[2*i+1]=hex[digest[i]&15];
    }
    out[64]=0;
}
static const struct qs_file *qs_known_file(const char *hash) {
    for (size_t i=0;i<sizeof qs_files/sizeof *qs_files;i++) if (!strcmp(hash,qs_files[i].sha256)) return &qs_files[i];
    return NULL;
}

/* "SDK 4.00 (09040001/04000031)" from a pair of {PS4, PS5} versions. */
static const char *qs_sdk_text(const uint32_t sdk[2],char out[48]) {
    if (sdk[1]) snprintf(out,48,"SDK %x.%02x (%08x/%08x)",sdk[1]>>24,sdk[1]>>16&255,sdk[0],sdk[1]);
    else snprintf(out,48,"unknown");
    return out;
}

/* The few lines of FGNG's status.txt that say how it is doing, in one line. */
static int qs_fgng_state(FILE *f,char *out,size_t size) {
    static const char *const keys[]={"state=","code=","why=","launch_code=","launch_why=","game_fps=","mode_live=","gpu_budget=","upscaler_hooked="};
    char line[512];
    size_t used=0;
    *out=0;
    while (fgets(line,sizeof line,f)) {
        line[strcspn(line,"\r\n")]=0;
        if (strncmp(line,"why=",4) && strncmp(line,"launch_why=",11)) {
            char *note=strstr(line," (");        /* FGNG explains its numbers in brackets */
            if (note) *note=0;
        }
        for (size_t i=0;i<sizeof keys/sizeof *keys;i++) {
            const size_t n=strlen(keys[i]);
            if (strncmp(line,keys[i],n) || !line[n]) continue;
            int wrote=snprintf(out+used,size-used,"%s%.90s",used ? " | " : "",line);
            if (wrote<0 || (size_t)wrote>=size-used) return 1;
            used+=(size_t)wrote;
            break;
        }
    }
    return used!=0;
}

/* FGNG writes its version on one of the first lines of its status.txt. Read only. */
static int qs_fgng_version(FILE *f,char out[48]) {
    char line[128];
    for (int i=0;f && i<8 && fgets(line,sizeof line,f);i++) {
        if (strncmp(line,"version=",8)) continue;
        line[8+strcspn(line+8," \r\n\t")]=0;
        snprintf(out,48,"%.47s",line+8);
        return *out!=0;
    }
    return 0;
}
