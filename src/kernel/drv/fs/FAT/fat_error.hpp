#pragma once

#include <global/type.hpp>
#include <lib/exception>
#include <HL/utility>
#include <HL/tuple>

namespace exception {

/**
 * FAT12/FAT16 模块异常。CDMMod::Code 负责通用错误，Fault 负责 FAT 独有的
 * 故障；两个枚举都没有 None，异常对象永远表示一次失败。
 */
class FAT16 : public CDMMod {
public:
    enum class Fault : u32 {
        VolumeLabel,
        BadCluster,
        BadChain,
        BadDirectory,
        BadIndex,
        InconsistentState,
        RollbackFailed,
    };

    Fault fault;
    u16 cluster = 0;
    u32 index = 0;

    explicit FAT16(Fault fault_, u16 cluster_ = 0, u32 index_ = 0)
    : CDMMod{CDMMod::Code::Fault}, fault{fault_}, cluster{cluster_}, index{index_} {}

    bool is_model() const {
        switch (fault) {
        case Fault::VolumeLabel:
            return false;
        default:
            return true;
        }
    }
};

} // namespace exception

/**
 * FAT 内部可预期错误状态。Ok 只用于返回值，不用于异常。
 */
enum class FatStatus : u8 {
    Ok,
    InvalidPath,
    InvalidName,
    NameTooLong,
    PathTooDeep,
    NotFound,
    Exists,
    NotDirectory,
    IsDirectory,
    DirectoryNotEmpty,
    ReadOnly,
    InvalidAttribute,
    InvalidHandle,
    NoSpace,
    FileTooLarge,
    IndexTooLarge,
    IoError,
    NotSupported,
};

inline exception::CDMMod::Code fat_common_code(FatStatus status) {
    using Code = exception::CDMMod::Code;
    switch (status) {
    case FatStatus::Ok: return Code::NotSupported;
    case FatStatus::InvalidPath: return Code::InvalidPath;
    case FatStatus::InvalidName: return Code::InvalidName;
    case FatStatus::NameTooLong: return Code::NameTooLong;
    case FatStatus::PathTooDeep: return Code::PathTooDeep;
    case FatStatus::NotFound: return Code::NotFound;
    case FatStatus::Exists: return Code::Exists;
    case FatStatus::NotDirectory: return Code::NotDirectory;
    case FatStatus::IsDirectory: return Code::IsDirectory;
    case FatStatus::DirectoryNotEmpty: return Code::DirectoryNotEmpty;
    case FatStatus::ReadOnly: return Code::ReadOnly;
    case FatStatus::InvalidAttribute: return Code::InvalidAttribute;
    case FatStatus::InvalidHandle: return Code::InvalidHandle;
    case FatStatus::NoSpace: return Code::NoSpace;
    case FatStatus::FileTooLarge: return Code::FileTooLarge;
    case FatStatus::IndexTooLarge: return Code::IndexTooLarge;
    case FatStatus::IoError: return Code::IoError;
    case FatStatus::NotSupported: return Code::NotSupported;
    }
    return Code::NotSupported;
}
