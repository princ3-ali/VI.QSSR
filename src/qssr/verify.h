/* A fingerprint identifies the tested PSML revision. For any other build,
   check the public interface before allowing it to reach the loader. */
#ifndef VI_QSSR_VERIFY_H
#define VI_QSSR_VERIFY_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <bearssl_hash.h>
#include <errno.h>
#include "prx.h"

static int qs_file_sha256(FILE *f,size_t size,uint8_t digest[32]) {
    if (fseek(f,0,SEEK_SET)) return 0;
    br_sha256_context ctx;
    br_sha256_init(&ctx);
    uint8_t buf[4096];
    while (size) {
        size_t n=fread(buf,1,size<sizeof buf ? size : sizeof buf,f);
        if (!n) return 0;
        br_sha256_update(&ctx,buf,n);
        size-=n;
    }
    br_sha256_out(&ctx,digest);
    return 1;
}

static enum qs_module_result qs_verify_module(const char *path,size_t size,
                                              const uint8_t expected[32],struct qs_module_info *out) {
    *out=(struct qs_module_info){0};
    FILE *f=fopen(path,"rb");
    if (!f) return errno==ENOENT ? QS_FILE_MISSING : QS_FILE_UNREADABLE;
    long length=fseek(f,0,SEEK_END) ? -1 : ftell(f);
    enum qs_module_result result=QS_FILE_UNREADABLE;
    if (length>=0 && (size_t)length!=size) {
        /* Reject unrelated files before streaming a variable-length candidate. */
        if (!qs_prx_offsets(f,length,&out->offsets)) result=QS_FILE_INVALID;
        else if (qs_file_sha256(f,(size_t)length,out->sha256)) result=QS_FILE_UNTESTED;
    } else if (length>=0 && qs_file_sha256(f,size,out->sha256)) {
        if (!memcmp(out->sha256,expected,sizeof out->sha256)) {
            out->offsets=qs_reference;
            result=QS_FILE_OK;
        } else {
            result=qs_prx_offsets(f,length,&out->offsets) ? QS_FILE_UNTESTED : QS_FILE_INVALID;
        }
    }
    if ((result==QS_FILE_OK || result==QS_FILE_UNTESTED) && !ferror(f)) {
        out->sdk_at=qs_prx_label(f,out->sdk);
        clearerr(f);
    }
    if (ferror(f)) result=QS_FILE_UNREADABLE;
    fclose(f);
    return result;
}
#endif
