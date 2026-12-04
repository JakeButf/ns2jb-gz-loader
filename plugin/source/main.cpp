// SPDX-License-Identifier: GPL-2.0-only
#include <switch.h>
#include <kaihen/plugin.h>
#include <cstring>
#include "protocol.hpp"
#include "stage.hpp"

extern "C" {
u32 __nx_applet_type = AppletType_None;
size_t __nx_heap_size = 0x200000;
void __appInit(void) {}
void __appExit(void) {}
}

namespace {
sloperina_plugin::Reply status = {sloperina_plugin::Magic, sloperina_plugin::Version,
    sloperina_plugin::Idle, 0, 0, 0};
Result handle(u32 command, const void* input, size_t input_size,
              void* output, size_t* output_size, void*) {
    (void)input;
    if (input_size) return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    if (command == sloperina_plugin::Prepare) {
        status.result = sloperina_plugin::prepare(status.processed, status.total);
        status.state = R_SUCCEEDED(status.result) ? sloperina_plugin::Armed : sloperina_plugin::Failed;
    } else if (command == sloperina_plugin::Cancel) {
        status.result = sloperina_plugin::cancel();
        if (R_SUCCEEDED(status.result)) status.state = sloperina_plugin::Idle;
    } else if (command != sloperina_plugin::Status) {
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    }
    std::memcpy(output, &status, sizeof(status));
    *output_size = sizeof(status);
    return 0;
}
} // namespace

int main(int, char**) {
    Handle ready = INVALID_HANDLE, control = INVALID_HANDLE;
    Result rc = pluginRuntimeInitializeWithService(&ready, &control);
    if (R_FAILED(rc)) return rc;
    rc = fsInitialize();
    if (R_FAILED(rc)) { pluginRuntimeExit(); return rc; }
    if (!fsdevGetDeviceFileSystem("sdmc")) rc = fsdevMountSdmc();
    if (R_FAILED(rc)) { fsExit(); pluginRuntimeExit(); return rc; }
    status.state = sloperina_plugin::armed() ? sloperina_plugin::Armed : sloperina_plugin::Idle;
    PluginService service = {};
    rc = pluginServiceStart(&service, control, handle, nullptr);
    if (R_FAILED(rc)) { fsExit(); pluginRuntimeExit(); return rc; }
    svcSignalEvent(ready);
    for (;;) svcSleepThread(1000000000ll);
}
