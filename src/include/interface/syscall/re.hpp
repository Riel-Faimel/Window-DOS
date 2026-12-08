#ifndef __include_interface_syscall_re_hpp
#define __include_interface_syscall_re_hpp

#include <global/type.hpp>

namespace syscall {
    
enum re : size_t {

print = 0x01,
run_thread,
stream_open,
stream_read_block,
cluster_open,
cluster_read,
stream_close,
cluster_close,
cluster_write,
cluster_list,
cluster_create,
cluster_delete,
exec,
wait,
stream_read_int,
stream_read_plain,
alloc,
free,
screen_open,
screen_info,
screen_flush,
screen_close,
screen_wait,

};

} // namespace syscall 

#endif