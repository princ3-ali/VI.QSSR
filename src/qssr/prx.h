/* Inspect the public PSML interface in a PS5 PRX. Only plain metadata is
   read here. The system module loader is still responsible for loading it. */
#pragma once
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "qssr.h"
#include "exports.h"

struct qs_self_header { uint32_t magic; uint8_t reserved[12]; uint64_t size; uint16_t count,pad[3]; };
struct qs_self_segment { uint64_t flags,offset,stored,size; };
struct qs_elf_header {
    uint8_t ident[16]; uint16_t type,machine; uint32_t version;
    uint64_t entry,phoff,shoff; uint32_t flags;
    uint16_t size,phsize,count,pad[3];
};
struct qs_phdr {
    uint32_t type,flags;
    uint64_t offset,va,pa,filesz,memsz,align;
};
struct qs_dyn { uint64_t tag,value; };
struct qs_sym {
    uint32_t name;
    uint8_t info,other;
    uint16_t section;
    uint64_t value,size;
};

static int qs_in_range(uint64_t at,uint64_t bytes,uint64_t end) {
    return at<=end && bytes<=end-at;
}

static int qs_psml_name(const char *strings,uint64_t length,uint64_t entry) {
    uint32_t index=(uint32_t)entry;
    return qs_in_range(index,sizeof QS_MODULE_NAME,length) &&
           !memcmp(strings+index,QS_MODULE_NAME,sizeof QS_MODULE_NAME);
}

/* The public library, Ex and internal libraries can share NIDs. Match the
   library and module IDs from this build instead of assuming a fixed suffix. */
static int qs_psml_symbols(const uint8_t *data,const struct qs_phdr *meta,
                           const struct qs_phdr *dyn,const struct qs_phdr *code,
                           struct qs_offsets *out) {
    enum { SYMTABSZ=0x6100003f, MODULE_INFO=0x61000043, EXPORT_LIB=0x61000047 };
    uint64_t str=0,strsz=0,sym=0,symsz=0,syment=0,module=0;
    const uint8_t *table=data+(dyn->va-meta->va);
    size_t n=0;
    for (;;n++) {
        struct qs_dyn e;
        if (!qs_in_range(n*sizeof e,sizeof e,dyn->filesz)) return 0;
        memcpy(&e,table+n*sizeof e,sizeof e);
        if (!e.tag) break;
        switch (e.tag) {
        case 5: str=e.value; break;       /* DT_STRTAB */
        case 6: sym=e.value; break;       /* DT_SYMTAB */
        case 10: strsz=e.value; break;    /* DT_STRSZ */
        case 11: syment=e.value; break;   /* DT_SYMENT */
        case SYMTABSZ: symsz=e.value; break;
        case MODULE_INFO: module=e.value; break;
        }
    }
    if (!module || !str || !sym || !symsz || syment!=sizeof(struct qs_sym) || symsz%syment ||
        str<meta->va || !qs_in_range(str-meta->va,strsz,meta->filesz) ||
        sym<meta->va || !qs_in_range(sym-meta->va,symsz,meta->filesz)) return 0;
    const char *strings=(const char *)data+(str-meta->va);
    if (!qs_psml_name(strings,strsz,module)) return 0;
    unsigned lib=UINT32_MAX,mod=module>>48;
    for (size_t i=0;i<n;i++) {
        struct qs_dyn e;
        memcpy(&e,table+i*sizeof e,sizeof e);
        if (e.tag==EXPORT_LIB && qs_psml_name(strings,strsz,e.value)) {
            if (lib!=UINT32_MAX) return 0;
            lib=e.value>>48;
        }
    }
    static const char ids[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-";
    if (lib>=64 || mod>=64) return 0;
    const char suffix[]={'#',ids[lib],'#',ids[mod],0};
#define QS_NID(field,nid,offset) nid,
    static const char nids[][12]={QS_PSML_EXPORTS(QS_NID)};
#undef QS_NID
    struct qs_offsets offsets={0};
    unsigned found=0;
    for (size_t i=0;i<symsz;i+=syment) {
        struct qs_sym s;
        memcpy(&s,data+(sym-meta->va)+i,sizeof s);
        if (s.info!=0x12 || !s.section || !qs_in_range(s.name,11+sizeof suffix,strsz)) continue;
        const char *name=strings+s.name;
        if (memcmp(name+11,suffix,sizeof suffix)) continue;
        for (unsigned j=0;j<QS_EXPORT_COUNT;j++) {
            if (memcmp(name,nids[j],11)) continue;
            if (!s.value || s.value>UINT32_MAX || s.value<code->va ||
                !qs_in_range(s.value-code->va,s.size?s.size:1,code->filesz) || offsets.rva[j]) return 0;
            for (unsigned k=0;k<QS_EXPORT_COUNT;k++) if (offsets.rva[k]==s.value) return 0;
            offsets.rva[j]=(uint32_t)s.value;
            found++;
        }
    }
    if (found!=QS_EXPORT_COUNT) return 0;
    *out=offsets;
    return 1;
}

static int qs_prx_offsets(FILE *f,uint64_t length,struct qs_offsets *out) {
    /* Both SELF variants store the ELF header after the segment table.
       Neither magic identifies a tested build. Check the full public interface. */
    struct qs_self_header self;
    struct qs_self_segment seg[64];
    struct qs_elf_header elf;
    struct qs_phdr ph[64];
    if (fseek(f,0,SEEK_SET) || fread(&self,sizeof self,1,f)!=1 ||
        (self.magic!=0xeef51454u && self.magic!=0x1d3d154fu) ||
        !self.count || self.count>64 || self.size>length ||
        fread(seg,sizeof *seg,self.count,f)!=self.count || fread(&elf,sizeof elf,1,f)!=1 ||
        memcmp(elf.ident,"\177ELF\2\1",6) || elf.type!=0xfe18 || elf.machine!=62 ||
        elf.phoff!=sizeof elf || elf.phsize!=sizeof *ph || !elf.count || elf.count>64 ||
        fread(ph,sizeof *ph,elf.count,f)!=elf.count) return 0;
    const struct qs_phdr *dyn=NULL,*code=NULL;
    for (unsigned i=0;i<elf.count;i++) {
        if (ph[i].type==2) dyn=ph+i; /* PT_DYNAMIC */
        if (ph[i].type==1 && (ph[i].flags&1)) code=ph+i; /* executable PT_LOAD */
        if (ph[i].type==0x6fffff01 && ph[i].filesz!=length-self.size) return 0;
    }
    if (!dyn || !code || !dyn->filesz || dyn->filesz%sizeof(struct qs_dyn)) return 0;
    int has_code=0;
    for (unsigned i=0;i<self.count;i++) {
        if (!qs_in_range(seg[i].offset,seg[i].stored,self.size)) return 0;
        unsigned index=(seg[i].flags>>20)&0xfff;
        if ((seg[i].flags&0x800) && index<elf.count && ph+index==code &&
            seg[i].stored && seg[i].size==code->filesz) has_code=1;
    }
    if (!has_code) return 0;
    for (unsigned i=0;i<self.count;i++) {
        const struct qs_self_segment *s=seg+i;
        unsigned index=(s->flags>>20)&0xfff;
        if (!(s->flags&0x800) || index>=elf.count) continue;
        const struct qs_phdr *meta=ph+index;
        if (meta->type!=1 || dyn->va<meta->va ||
            !qs_in_range(dyn->va-meta->va,dyn->filesz,meta->filesz)) continue;
        if (s->stored!=s->size || s->size!=meta->filesz || s->size>1024*1024 ||
            s->offset>LONG_MAX || fseek(f,(long)s->offset,SEEK_SET)) return 0;
        uint8_t *data=malloc(s->size);
        if (!data) return 0;
        int ok=fread(data,1,s->size,f)==s->size && qs_psml_symbols(data,meta,dyn,code,out);
        free(data);
        return ok;
    }
    return 0;
}

/* The SDK version the module says it was built with, {PS4, PS5}. The console
   compares it when the game loads the module. Returns where it is in the file, 0 = not found. */
static uint64_t qs_prx_label(FILE *f,uint32_t out[2]) {
    struct qs_self_header self;
    struct qs_self_segment seg[64];
    struct qs_elf_header elf;
    struct qs_phdr ph[64];
    if (fseek(f,0,SEEK_SET) || fread(&self,sizeof self,1,f)!=1 || !self.count || self.count>64 ||
        fread(seg,sizeof *seg,self.count,f)!=self.count || fread(&elf,sizeof elf,1,f)!=1 ||
        memcmp(elf.ident,"\177ELF\2\1",6) || !elf.count || elf.count>64 ||
        fread(ph,sizeof *ph,elf.count,f)!=elf.count) return 0;
    for (unsigned i=0;i<elf.count;i++) for (unsigned j=0;ph[i].type==0x61000002 && j<self.count;j++) {
        const unsigned index=(seg[j].flags>>20)&0xfff;
        uint32_t words[6];
        if (!(seg[j].flags&0x800) || index>=elf.count || ph[index].type!=1 || seg[j].stored!=seg[j].size ||
            ph[i].va<ph[index].va || !qs_in_range(ph[i].va-ph[index].va,sizeof words,seg[j].size)) continue;
        const uint64_t at=seg[j].offset+(ph[i].va-ph[index].va);
        if (at>LONG_MAX || fseek(f,(long)at,SEEK_SET) || fread(words,sizeof words,1,f)!=1 || words[2]!=0x3c13f4bf) return 0;
        out[0]=words[4];
        out[1]=words[5];
        return at+16;
    }
    return 0;
}
