#ifndef _NSP_MTP_DATABASE_H
#define _NSP_MTP_DATABASE_H

#include "MtpDatabase.h"
#include "MtpDataPacket.h"
#include "MtpObjectInfo.h"
#include "MtpProperty.h"
#include "MtpStringBuffer.h"
#include "mtp.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
#include "titles.h"
}

namespace android {

class NspMtpDatabase : public MtpDatabase {
private:
    TitleList* mTitleList;

    static const MtpStorageID kStorageId = 0x00010001;

    static const MtpObjectProperty kSupportedProps[];
    static const int kNumSupportedProps;

    TitleInfo* getTitleForHandle(MtpObjectHandle handle) {
        if (handle < 1 || handle > mTitleList->count)
            return nullptr;
        return &mTitleList->titles[handle - 1];
    }

    static const char* getTypeString(NcmContentMetaType type) {
        switch (type) {
            case NcmContentMetaType_Patch:          return "UPD";
            case NcmContentMetaType_AddOnContent:   return "DLC";
            default:                                return "BASE";
        }
    }

    static std::string sanitizeFilename(const std::string& name) {
        std::string result = name;
        for (auto& c : result) {
            switch (c) {
                case ':': case '/': case '\\': case '*':
                case '?': case '"': case '<':  case '>': case '|':
                    c = '_';
            }
        }
        return result;
    }

    std::string buildFilename(TitleInfo* title) {
        char buf[768];
        snprintf(buf, sizeof(buf), "%s [%016lX][v%u][%s].nsp",
                 title->name,
                 (unsigned long)title->title_id,
                 (unsigned)title->version,
                 getTypeString(title->meta_type));
        return sanitizeFilename(buf);
    }

    void writePropertyEntry(MtpDataPacket& packet, MtpObjectHandle handle,
                            MtpObjectProperty prop, TitleInfo* title) {
        packet.putUInt32(handle);
        packet.putUInt16(prop);

        std::string filename;
        switch (prop) {
            case MTP_PROPERTY_STORAGE_ID:
                packet.putUInt16(MTP_TYPE_UINT32);
                packet.putUInt32(kStorageId);
                break;
            case MTP_PROPERTY_OBJECT_FORMAT:
                packet.putUInt16(MTP_TYPE_UINT16);
                packet.putUInt16(MTP_FORMAT_UNDEFINED);
                break;
            case MTP_PROPERTY_OBJECT_SIZE:
                packet.putUInt16(MTP_TYPE_UINT64);
                packet.putUInt64(title->total_nsp_size);
                break;
            case MTP_PROPERTY_OBJECT_FILE_NAME:
            case MTP_PROPERTY_NAME:
                filename = buildFilename(title);
                packet.putUInt16(MTP_TYPE_STR);
                packet.putString(filename.c_str());
                break;
            case MTP_PROPERTY_PARENT_OBJECT:
                packet.putUInt16(MTP_TYPE_UINT32);
                packet.putUInt32(0);
                break;
            case MTP_PROPERTY_PERSISTENT_UID:
                packet.putUInt16(MTP_TYPE_UINT128);
                packet.putUInt128((uint64_t)handle);
                break;
            case MTP_PROPERTY_DATE_MODIFIED:
                packet.putUInt16(MTP_TYPE_STR);
                packet.putString("20250101T000000");
                break;
            default:
                packet.putUInt16(MTP_TYPE_UNDEFINED);
                break;
        }
    }

public:
    NspMtpDatabase(TitleList* list) : mTitleList(list) {}
    virtual ~NspMtpDatabase() {}

    bool isHandleValid(MtpObjectHandle handle) override {
        return handle >= 1 && handle <= mTitleList->count;
    }

    void addStoragePath(const MtpString& path, const MtpString& displayName,
                        MtpStorageID storage, bool hidden) override {
    }

    void removeStorage(MtpStorageID storage) override {
    }

    MtpObjectHandle beginSendObject(const MtpString& path, MtpObjectFormat format,
                                    MtpObjectHandle parent, MtpStorageID storage,
                                    uint64_t size, time_t modified) override {
        return kInvalidObjectHandle;
    }

    void endSendObject(const MtpString& path, MtpObjectHandle handle,
                       MtpObjectFormat format, bool succeeded) override {
    }

    MtpObjectHandleList* getObjectList(MtpStorageID storageID, MtpObjectFormat format,
                                       MtpObjectHandle parent) override {
        auto* list = new MtpObjectHandleList();
        if (parent == 0 || parent == MTP_PARENT_ROOT) {
            for (uint32_t i = 1; i <= mTitleList->count; i++)
                list->push_back(i);
        }
        return list;
    }

    int getNumObjects(MtpStorageID storageID, MtpObjectFormat format,
                      MtpObjectHandle parent) override {
        if (parent == 0 || parent == MTP_PARENT_ROOT)
            return (int)mTitleList->count;
        return 0;
    }

    MtpObjectFormatList* getSupportedPlaybackFormats() override {
        auto* list = new MtpObjectFormatList();
        list->push_back(MTP_FORMAT_UNDEFINED);
        list->push_back(MTP_FORMAT_ASSOCIATION);
        return list;
    }

    MtpObjectFormatList* getSupportedCaptureFormats() override {
        return new MtpObjectFormatList();
    }

    MtpObjectPropertyList* getSupportedObjectProperties(MtpObjectFormat format) override {
        auto* list = new MtpObjectPropertyList();
        for (int i = 0; i < kNumSupportedProps; i++)
            list->push_back(kSupportedProps[i]);
        return list;
    }

    MtpDevicePropertyList* getSupportedDeviceProperties() override {
        auto* list = new MtpDevicePropertyList();
        list->push_back(MTP_DEVICE_PROPERTY_DEVICE_FRIENDLY_NAME);
        return list;
    }

    MtpResponseCode getObjectPropertyValue(MtpObjectHandle handle,
                                           MtpObjectProperty property,
                                           MtpDataPacket& packet) override {
        TitleInfo* title = getTitleForHandle(handle);
        if (!title)
            return MTP_RESPONSE_INVALID_OBJECT_HANDLE;

        std::string filename;
        switch (property) {
            case MTP_PROPERTY_STORAGE_ID:
                packet.putUInt32(kStorageId);
                break;
            case MTP_PROPERTY_OBJECT_FORMAT:
                packet.putUInt16(MTP_FORMAT_UNDEFINED);
                break;
            case MTP_PROPERTY_OBJECT_SIZE:
                packet.putUInt64(title->total_nsp_size);
                break;
            case MTP_PROPERTY_OBJECT_FILE_NAME:
            case MTP_PROPERTY_NAME:
                filename = buildFilename(title);
                packet.putString(filename.c_str());
                break;
            case MTP_PROPERTY_PARENT_OBJECT:
                packet.putUInt32(0);
                break;
            case MTP_PROPERTY_PERSISTENT_UID:
                packet.putUInt128((uint64_t)handle);
                break;
            case MTP_PROPERTY_DATE_MODIFIED:
                packet.putString("20250101T000000");
                break;
            default:
                return MTP_RESPONSE_OBJECT_PROP_NOT_SUPPORTED;
        }
        return MTP_RESPONSE_OK;
    }

    MtpResponseCode setObjectPropertyValue(MtpObjectHandle handle,
                                           MtpObjectProperty property,
                                           MtpDataPacket& packet) override {
        return MTP_RESPONSE_OBJECT_WRITE_PROTECTED;
    }

    MtpResponseCode getDevicePropertyValue(MtpDeviceProperty property,
                                           MtpDataPacket& packet) override {
        if (property == MTP_DEVICE_PROPERTY_DEVICE_FRIENDLY_NAME) {
            packet.putString("DumpSwitch");
            return MTP_RESPONSE_OK;
        }
        return MTP_RESPONSE_DEVICE_PROP_NOT_SUPPORTED;
    }

    MtpResponseCode setDevicePropertyValue(MtpDeviceProperty property,
                                           MtpDataPacket& packet) override {
        return MTP_RESPONSE_OPERATION_NOT_SUPPORTED;
    }

    MtpResponseCode resetDeviceProperty(MtpDeviceProperty property) override {
        return MTP_RESPONSE_OPERATION_NOT_SUPPORTED;
    }

    MtpResponseCode getObjectPropertyList(MtpObjectHandle handle,
                                          uint32_t format, uint32_t property,
                                          int groupCode, int depth,
                                          MtpDataPacket& packet) override {
        std::vector<MtpObjectHandle> handles;
        if (handle == 0 || handle == 0xFFFFFFFF) {
            for (uint32_t i = 1; i <= mTitleList->count; i++)
                handles.push_back(i);
        } else {
            if (!isHandleValid(handle))
                return MTP_RESPONSE_INVALID_OBJECT_HANDLE;
            handles.push_back(handle);
        }

        std::vector<MtpObjectProperty> props;
        if (property == 0xFFFFFFFF) {
            for (int i = 0; i < kNumSupportedProps; i++)
                props.push_back(kSupportedProps[i]);
        } else {
            props.push_back((MtpObjectProperty)property);
        }

        uint32_t count = (uint32_t)(handles.size() * props.size());
        packet.putUInt32(count);

        for (auto h : handles) {
            TitleInfo* title = getTitleForHandle(h);
            if (!title) continue;
            for (auto p : props)
                writePropertyEntry(packet, h, p, title);
        }

        return MTP_RESPONSE_OK;
    }

    MtpResponseCode getObjectInfo(MtpObjectHandle handle,
                                  MtpObjectInfo& info) override {
        TitleInfo* title = getTitleForHandle(handle);
        if (!title)
            return MTP_RESPONSE_INVALID_OBJECT_HANDLE;

        std::string filename = buildFilename(title);

        info.mHandle = handle;
        info.mStorageID = kStorageId;
        info.mFormat = MTP_FORMAT_UNDEFINED;
        info.mProtectionStatus = 0x8001;
        info.mCompressedSize = (title->total_nsp_size > 0xFFFFFFFF)
                                   ? 0xFFFFFFFF
                                   : (uint32_t)title->total_nsp_size;
        info.mThumbFormat = 0;
        info.mThumbCompressedSize = 0;
        info.mThumbPixWidth = 0;
        info.mThumbPixHeight = 0;
        info.mImagePixWidth = 0;
        info.mImagePixHeight = 0;
        info.mImagePixDepth = 0;
        info.mParent = 0;
        info.mAssociationType = 0;
        info.mAssociationDesc = 0;
        info.mSequenceNumber = 0;
        info.mName = strdup(filename.c_str());
        info.mDateCreated = 0;
        info.mDateModified = 0;
        info.mKeywords = strdup("");

        return MTP_RESPONSE_OK;
    }

    void* getThumbnail(MtpObjectHandle handle, size_t& outThumbSize) override {
        outThumbSize = 0;
        return nullptr;
    }

    MtpResponseCode getObjectFilePath(MtpObjectHandle handle,
                                      MtpString& outFilePath,
                                      int64_t& outFileLength,
                                      MtpObjectFormat& outFormat) override {
        TitleInfo* title = getTitleForHandle(handle);
        if (!title)
            return MTP_RESPONSE_INVALID_OBJECT_HANDLE;

        char vpath[64];
        snprintf(vpath, sizeof(vpath), "virtual://%u", (unsigned)(handle - 1));
        outFilePath = vpath;
        outFileLength = (int64_t)title->total_nsp_size;
        outFormat = MTP_FORMAT_UNDEFINED;
        return MTP_RESPONSE_OK;
    }

    MtpResponseCode deleteFile(MtpObjectHandle handle) override {
        return MTP_RESPONSE_OBJECT_WRITE_PROTECTED;
    }

    MtpResponseCode moveFile(MtpObjectHandle handle,
                             MtpObjectHandle new_parent) override {
        return MTP_RESPONSE_OBJECT_WRITE_PROTECTED;
    }

    MtpObjectHandleList* getObjectReferences(MtpObjectHandle handle) override {
        return new MtpObjectHandleList();
    }

    MtpResponseCode setObjectReferences(MtpObjectHandle handle,
                                        MtpObjectHandleList* references) override {
        return MTP_RESPONSE_OK;
    }

    MtpProperty* getObjectPropertyDesc(MtpObjectProperty property,
                                       MtpObjectFormat format) override {
        MtpProperty* result = nullptr;
        switch (property) {
            case MTP_PROPERTY_STORAGE_ID:
                result = new MtpProperty(property, MTP_TYPE_UINT32);
                break;
            case MTP_PROPERTY_OBJECT_FORMAT:
                result = new MtpProperty(property, MTP_TYPE_UINT16);
                break;
            case MTP_PROPERTY_OBJECT_SIZE:
                result = new MtpProperty(property, MTP_TYPE_UINT64);
                break;
            case MTP_PROPERTY_OBJECT_FILE_NAME:
                result = new MtpProperty(property, MTP_TYPE_STR);
                break;
            case MTP_PROPERTY_PARENT_OBJECT:
                result = new MtpProperty(property, MTP_TYPE_UINT32);
                break;
            case MTP_PROPERTY_NAME:
                result = new MtpProperty(property, MTP_TYPE_STR);
                break;
            case MTP_PROPERTY_PERSISTENT_UID:
                result = new MtpProperty(property, MTP_TYPE_UINT128);
                break;
            case MTP_PROPERTY_DATE_MODIFIED:
                result = new MtpProperty(property, MTP_TYPE_STR);
                result->setFormDateTime();
                break;
        }
        return result;
    }

    MtpProperty* getDevicePropertyDesc(MtpDeviceProperty property) override {
        if (property == MTP_DEVICE_PROPERTY_DEVICE_FRIENDLY_NAME) {
            MtpProperty* result = new MtpProperty(property, MTP_TYPE_STR);
            result->mDefaultValue.str = strdup("DumpSwitch");
            result->mCurrentValue.str = strdup("DumpSwitch");
            return result;
        }
        return nullptr;
    }

    void sessionStarted(MtpServer* server) override {
    }

    void sessionEnded() override {
    }
};

const MtpObjectProperty NspMtpDatabase::kSupportedProps[] = {
    MTP_PROPERTY_STORAGE_ID,
    MTP_PROPERTY_OBJECT_FORMAT,
    MTP_PROPERTY_OBJECT_SIZE,
    MTP_PROPERTY_OBJECT_FILE_NAME,
    MTP_PROPERTY_PARENT_OBJECT,
    MTP_PROPERTY_NAME,
    MTP_PROPERTY_PERSISTENT_UID,
    MTP_PROPERTY_DATE_MODIFIED,
};

const int NspMtpDatabase::kNumSupportedProps =
    sizeof(NspMtpDatabase::kSupportedProps) / sizeof(NspMtpDatabase::kSupportedProps[0]);

}; // namespace android

#endif // _NSP_MTP_DATABASE_H
