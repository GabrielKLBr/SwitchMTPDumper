#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "titles.h"

static NcmContentStorage g_nand_cs;
static NcmContentStorage g_sd_cs;
static bool g_nand_open = false;
static bool g_sd_open = false;

Result titlesInit(void) {
    Result rc = nsInitialize();
    if (R_FAILED(rc)) return rc;

    rc = ncmInitialize();
    if (R_FAILED(rc)) {
        nsExit();
        return rc;
    }

    rc = ncmOpenContentStorage(&g_nand_cs, NcmStorageId_BuiltInUser);
    g_nand_open = R_SUCCEEDED(rc);

    rc = ncmOpenContentStorage(&g_sd_cs, NcmStorageId_SdCard);
    g_sd_open = R_SUCCEEDED(rc);

    return 0;
}

void titlesExit(void) {
    if (g_nand_open) ncmContentStorageClose(&g_nand_cs);
    if (g_sd_open)   ncmContentStorageClose(&g_sd_cs);
    ncmExit();
    nsExit();
}

static NcmContentStorage *getStorage(NcmStorageId id) {
    if (id == NcmStorageId_SdCard && g_sd_open)          return &g_sd_cs;
    if (id == NcmStorageId_BuiltInUser && g_nand_open)   return &g_nand_cs;
    return NULL;
}

static void contentIdToStr(const NcmContentId *id, char *out) {
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out[i * 2]     = hex[id->c[i] >> 4];
        out[i * 2 + 1] = hex[id->c[i] & 0xF];
    }
    out[32] = '\0';
}

static u64 contentInfoGetSize(const NcmContentInfo *info) {
    u64 size = 0;
    ncmContentInfoSizeToU64(info, &size);
    return size;
}

static void buildPfs0Header(TitleInfo *title) {
    u32 file_count = title->content_count;
    u32 string_table_size = 0;
    u32 string_offsets[MAX_TITLE_CONTENTS];

    for (u32 i = 0; i < file_count; i++) {
        string_offsets[i] = string_table_size;
        /* filename: <content_id_hex>.nca  or  <content_id_hex>.cnmt.nca */
        u32 name_len = 32 + 4; /* id + ".nca" */
        if (title->contents[i].type == NcmContentType_Meta)
            name_len = 32 + 9; /* id + ".cnmt.nca" */
        string_table_size += name_len + 1;
    }

    u32 st_aligned = (string_table_size + 0x1F) & ~0x1F;
    u32 hdr_size   = 0x10 + file_count * 0x18 + st_aligned;

    title->pfs0_header_size = hdr_size;
    title->pfs0_header = (u8 *)calloc(1, hdr_size);
    if (!title->pfs0_header) return;

    u8 *p = title->pfs0_header;

    /* PFS0 magic + counts */
    memcpy(p, "PFS0", 4);
    *(u32 *)(p + 4)  = file_count;
    *(u32 *)(p + 8)  = st_aligned;
    *(u32 *)(p + 12) = 0;
    p += 0x10;

    /* file entry table */
    u64 data_off = 0;
    for (u32 i = 0; i < file_count; i++) {
        *(u64 *)(p + 0)  = data_off;
        *(u64 *)(p + 8)  = title->contents[i].size;
        *(u32 *)(p + 16) = string_offsets[i];
        *(u32 *)(p + 20) = 0;
        p += 0x18;
        data_off += title->contents[i].size;
    }

    /* string table */
    for (u32 i = 0; i < file_count; i++) {
        int n;
        if (title->contents[i].type == NcmContentType_Meta)
            n = sprintf((char *)p, "%s.cnmt.nca", title->contents[i].id_str);
        else
            n = sprintf((char *)p, "%s.nca", title->contents[i].id_str);
        p += n + 1;
    }

    title->total_nsp_size = (u64)hdr_size + data_off;
}

static Result enumerateStorage(TitleList *list, NcmStorageId storage_id) {
    NcmContentMetaDatabase db;
    Result rc = ncmOpenContentMetaDatabase(&db, storage_id);
    if (R_FAILED(rc)) return rc;

    s32 total = 0, written = 0;
    rc = ncmContentMetaDatabaseList(&db, &total, &written, NULL, 0,
            NcmContentMetaType_Unknown, 0, 0, UINT64_MAX, NcmContentInstallType_Full);
    if (R_FAILED(rc) || total == 0) {
        ncmContentMetaDatabaseClose(&db);
        return 0;
    }

    NcmContentMetaKey *keys = calloc(total, sizeof(NcmContentMetaKey));
    if (!keys) { ncmContentMetaDatabaseClose(&db); return 0; }

    rc = ncmContentMetaDatabaseList(&db, &total, &written, keys, total,
            NcmContentMetaType_Unknown, 0, 0, UINT64_MAX, NcmContentInstallType_Full);
    if (R_FAILED(rc)) { free(keys); ncmContentMetaDatabaseClose(&db); return rc; }

    for (s32 i = 0; i < written; i++) {
        if (keys[i].id < 0x0100000000000000ULL) continue;

        if (list->count >= list->capacity) {
            u32 nc = list->capacity * 2;
            TitleInfo *nt = realloc(list->titles, nc * sizeof(TitleInfo));
            if (!nt) continue;
            list->titles   = nt;
            list->capacity = nc;
        }

        TitleInfo *t = &list->titles[list->count];
        memset(t, 0, sizeof(*t));
        t->title_id   = keys[i].id;
        t->version    = keys[i].version;
        t->storage_id = storage_id;
        t->meta_type  = (NcmContentMetaType)keys[i].type;

        /* resolve base application id for name lookup */
        u64 app_id = t->title_id;
        if (t->meta_type == NcmContentMetaType_Patch)
            app_id = t->title_id ^ 0x800;
        else if (t->meta_type == NcmContentMetaType_AddOnContent)
            app_id = (t->title_id & 0xFFFFFFFFFFFFE000ULL);

        NsApplicationControlData ctrl;
        u64 ctrl_sz = 0;
        rc = nsGetApplicationControlData(NsApplicationControlSource_Storage, app_id,
                &ctrl, sizeof(ctrl), &ctrl_sz);
        if (R_SUCCEEDED(rc)) {
            NacpLanguageEntry *lang = NULL;
            nacpGetLanguageEntry(&ctrl.nacp, &lang);
            if (lang && lang->name[0])
                snprintf(t->name, sizeof(t->name), "%s", lang->name);
        }
        if (!t->name[0])
            snprintf(t->name, sizeof(t->name), "Unknown [%016lX]", t->title_id);

        /* enumerate NCAs for this title */
        NcmContentInfo cinfo[MAX_TITLE_CONTENTS];
        s32 cwritten = 0;
        rc = ncmContentMetaDatabaseListContentInfo(&db, &cwritten,
                cinfo, MAX_TITLE_CONTENTS, &keys[i], 0);
        if (R_FAILED(rc) || cwritten == 0) continue;

        t->content_count = (u32)cwritten;
        for (s32 j = 0; j < cwritten; j++) {
            t->contents[j].content_id = cinfo[j].content_id;
            t->contents[j].storage_id = storage_id;
            t->contents[j].size       = contentInfoGetSize(&cinfo[j]);
            t->contents[j].type       = (NcmContentType)cinfo[j].content_type;
            contentIdToStr(&cinfo[j].content_id, t->contents[j].id_str);
        }

        buildPfs0Header(t);
        if (t->pfs0_header)
            list->count++;
    }

    free(keys);
    ncmContentMetaDatabaseClose(&db);
    return 0;
}

Result titlesEnumerate(TitleList *list) {
    list->capacity = 256;
    list->count    = 0;
    list->titles   = calloc(list->capacity, sizeof(TitleInfo));
    if (!list->titles) return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);

    enumerateStorage(list, NcmStorageId_BuiltInUser);
    enumerateStorage(list, NcmStorageId_SdCard);
    return 0;
}

void titlesFree(TitleList *list) {
    if (!list->titles) return;
    for (u32 i = 0; i < list->count; i++)
        free(list->titles[i].pfs0_header);
    free(list->titles);
    memset(list, 0, sizeof(*list));
}

s64 titlesReadNspData(TitleInfo *title, u64 offset, void *buffer, u64 size) {
    if (offset >= title->total_nsp_size) return 0;
    if (offset + size > title->total_nsp_size)
        size = title->total_nsp_size - offset;

    u8 *buf = (u8 *)buffer;
    u64 total_read = 0;

    /* region 1: PFS0 header */
    if (offset < title->pfs0_header_size) {
        u64 n = title->pfs0_header_size - offset;
        if (n > size) n = size;
        memcpy(buf, title->pfs0_header + offset, n);
        buf        += n;
        total_read += n;
        size       -= n;
        offset      = title->pfs0_header_size;
    }
    if (size == 0) return (s64)total_read;

    /* region 2: NCA data */
    u64 data_off = offset - title->pfs0_header_size;

    for (u32 i = 0; i < title->content_count && size > 0; i++) {
        u64 nca_sz = title->contents[i].size;
        if (data_off >= nca_sz) {
            data_off -= nca_sz;
            continue;
        }

        u64 n = nca_sz - data_off;
        if (n > size) n = size;

        NcmContentStorage *cs = getStorage(title->contents[i].storage_id);
        if (cs) {
            Result rc = ncmContentStorageReadContentIdFile(cs, buf, n,
                    &title->contents[i].content_id, (s64)data_off);
            if (R_FAILED(rc))
                memset(buf, 0, n);
        } else {
            memset(buf, 0, n);
        }

        buf        += n;
        total_read += n;
        size       -= n;
        data_off    = 0;
    }

    return (s64)total_read;
}
