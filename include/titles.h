#pragma once
#include <switch.h>

#define MAX_TITLE_CONTENTS 32

typedef struct {
    NcmContentId content_id;
    NcmStorageId storage_id;
    u64 size;
    NcmContentType type;
    char id_str[33];
} TitleContentInfo;

typedef struct {
    u64 title_id;
    u32 version;
    NcmStorageId storage_id;
    NcmContentMetaType meta_type;
    char name[512];

    u8 *pfs0_header;
    u32 pfs0_header_size;
    u64 total_nsp_size;

    TitleContentInfo contents[MAX_TITLE_CONTENTS];
    u32 content_count;
} TitleInfo;

typedef struct {
    TitleInfo *titles;
    u32 count;
    u32 capacity;
} TitleList;

Result titlesInit(void);
void titlesExit(void);
Result titlesEnumerate(TitleList *list);
void titlesFree(TitleList *list);
s64 titlesReadNspData(TitleInfo *title, u64 offset, void *buffer, u64 size);
