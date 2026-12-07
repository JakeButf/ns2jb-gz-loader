// SPDX-License-Identifier: GPL-2.0-only
#include <switch.h>
#include <kaihen.h>
#include <switch/crypto/sha256.h>
#include <inttypes.h>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../../plugin/source/protocol.hpp"
#include "package.hpp"
#include "updater.hpp"

namespace {
constexpr u64 Program = 0x0400486024dec000ull;
constexpr Result BadGame = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr u8 BuildId[32] = {0x33,0xfa,0x6c,0x2c,0x23,0x84,0x82,0x82,0xa7,0x7e,0x8b,0x88,0xa0,0xa9,0x3f,0x48,0x87,0xc5,0x59,0x20};
constexpr u8 HeaderSha[32] = {0x9f,0x61,0x1e,0x9d,0x0f,0x11,0xc3,0x02,0x89,0xfc,0x43,0x9a,0x83,0xb8,0x95,0x34,0x7e,0x48,0xb1,0x73,0x96,0x93,0xab,0x1c,0x26,0x68,0x5b,0xb5,0x15,0xaf,0x31,0x3d};
constexpr u8 NpdmSha[32] = {0x19,0x91,0x74,0x7d,0x18,0xbc,0x9f,0x3c,0xdc,0x0e,0x5d,0xc9,0xe6,0x3f,0xf0,0x0a,0x0a,0x28,0xe5,0x57,0xb5,0x77,0x1b,0xc5,0xb2,0xf4,0xd1,0xb1,0x04,0x22,0x60,0x96};

Result readExact(FsFileSystem* fs, const char* name, void* data, u64 size, bool exact) {
    FsFile file = {};
    Result rc = fsFsOpenFile(fs,name,FsOpenMode_Read,&file);
    if (R_FAILED(rc)) return rc;
    s64 actual = 0;
    rc = fsFileGetSize(&file,&actual);
    if (R_SUCCEEDED(rc) && (actual < static_cast<s64>(size) || (exact && actual != static_cast<s64>(size)))) rc = BadGame;
    u64 received = 0;
    if (R_SUCCEEDED(rc)) rc = fsFileRead(&file,0,data,size,FsReadOption_None,&received);
    if (R_SUCCEEDED(rc) && received != size) rc = BadGame;
    fsFileClose(&file);
    return rc;
}

Result inspectStorage(Handle root, u8 storage) {
    Service loader = {};
    serviceCreate(&loader,root);
    loader.own_handle = false;
    const struct { u8 attributes; u8 storage; u64 program; } request = {1,storage,Program};
    u8 info[0x1a4] = {};
    FsFileSystem fs = {};
    Result rc = serviceDispatchIn(&loader,0,request,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
        .buffers = {{info,sizeof(info)}},
        .out_num_objects = 1, .out_objects = &fs.s);
    if (R_FAILED(rc)) return rc;
    u8 header[0x100] = {}, npdm[1828] = {}, sha[32] = {};
    rc = readExact(&fs,"/main",header,sizeof(header),false);
    if (R_SUCCEEDED(rc)) {
        sha256CalculateHash(sha,header,sizeof(header));
        if (std::memcmp(header,"NSO0",4) || std::memcmp(header+0x40,BuildId,32) ||
            std::memcmp(sha,HeaderSha,32)) rc = BadGame;
    }
    if (R_SUCCEEDED(rc)) rc = readExact(&fs,"/main.npdm",npdm,sizeof(npdm),true);
    if (R_SUCCEEDED(rc)) {
        sha256CalculateHash(sha,npdm,sizeof(npdm));
        if (std::memcmp(sha,NpdmSha,32)) rc = BadGame;
    }
    fsFsClose(&fs);
    return rc;
}

Result inspectGame(Service* hen) {
    Handle root = INVALID_HANDLE;
    Result rc = henGetLoaderRoot(hen,&root);
    if (R_FAILED(rc)) return rc;
    Result last = BadGame;
    for (u8 storage : {u8(NcmStorageId_BuiltInUser),u8(NcmStorageId_SdCard),u8(NcmStorageId_GameCard)}) {
        const Result candidate = inspectStorage(root,storage);
        if (R_SUCCEEDED(candidate)) { last = 0; break; }
        last = candidate;
    }
    svcCloseHandle(root);
    return last;
}

Result readStatus(Service* plugin, sloperina_plugin::Reply& reply) {
    reply = {};
    Result rc = serviceDispatchOut(plugin,sloperina_plugin::Status,reply);
    if (R_SUCCEEDED(rc) && (reply.magic != sloperina_plugin::Magic ||
        reply.version != sloperina_plugin::Version || reply.state > sloperina_plugin::Failed)) rc = BadGame;
    return rc;
}

void draw(const sloperina_plugin::Reply& status, Result rc, const char* message,
          const char* update_message, bool update_available) {
    std::printf("\x1b[2J\x1b[HSloperina GZ | OoT 1.0.0\n\n");
    if (R_FAILED(rc)) {
        std::printf("Loader plugin did not start (0x%08" PRIx32 ").\n",rc);
        std::printf("Install the ZIP's plugin and restart kaiHEN.\n");
    }
    else if (status.state == sloperina_plugin::Armed) {
        std::printf("Ready. The next normal OoT launch loads Sloperina.\n");
        std::printf("Close OoT with HOME, then open it normally. No button or time limit.\n");
    } else if (status.state == sloperina_plugin::Failed)
        std::printf("Last check failed (0x%08" PRIx32 ").\n",status.result);
    else std::printf("Ready to check and arm.\n");
    if (message) std::printf("\n%s\n",message);
    if (R_SUCCEEDED(rc) && status.state != sloperina_plugin::Armed)
        std::printf("\nA: Build package and arm\n");
    if (R_SUCCEEDED(rc) && status.state == sloperina_plugin::Armed) std::printf("B: Cancel\n");
    if (R_SUCCEEDED(rc) && status.state != sloperina_plugin::Armed)
        std::printf("Y: %s GitHub update\n",update_available ? "Install checked" : "Check for");
    std::printf("PLUS: Exit\n");
    if (update_message) std::printf("\n%s\n",update_message);
}
} // namespace

int main(int, char**) {
    if (!consoleInit(nullptr)) return 1;
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    PadState pad; padInitializeDefault(&pad);
    Service ro = {}, hen = {}, plugin = {};
    Result rc = kaihenGetRoSession(&ro);
    if (R_SUCCEEDED(rc)) rc = kaihenOpenHomebrewSession(&ro,&hen);
    if (R_SUCCEEDED(rc)) {
        HenPluginName name = {};
        std::memcpy(name.name,"sloperina-loader",sizeof("sloperina-loader"));
        rc = henOpenPlugin(&hen,&name,&plugin);
    }
    sloperina_plugin::Reply status = {};
    if (R_SUCCEEDED(rc)) rc = readStatus(&plugin,status);
    updater::Manifest manifest;
    bool available = false, redraw = true;
    const char* message = nullptr;
    const char* update_message = nullptr;
    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 down = padGetButtonsDown(&pad);
        if (down & HidNpadButton_Plus) break;
        if (R_SUCCEEDED(rc) && status.state != sloperina_plugin::Armed && (down & HidNpadButton_A)) {
            message = "Checking OoT and building your private package on SD...";
            draw(status,rc,message,update_message,available); consoleUpdate(nullptr);
            const Result game_rc = inspectGame(&hen);
            const char* package_error = nullptr;
            if (R_FAILED(game_rc))
                message = game_rc == BadGame ? "Unsupported OoT build. This release requires 1.0.0."
                                             : "Could not inspect the installed OoT game.";
            else if (!package::ensure(&hen, package_error)) message = package_error;
            else {
                Result action_rc = serviceDispatchOut(&plugin,sloperina_plugin::Prepare,status);
                if (R_SUCCEEDED(action_rc)) action_rc = readStatus(&plugin,status);
                if (R_FAILED(action_rc)) {
                    rc = action_rc;
                    message = "The plugin could not arm the package.";
                } else message = status.state == sloperina_plugin::Failed
                    ? "Private package verification failed. OoT was not armed." : nullptr;
            }
            redraw = true;
        }
        if (R_SUCCEEDED(rc) && status.state == sloperina_plugin::Armed && (down & HidNpadButton_B)) {
            rc = serviceDispatchOut(&plugin,sloperina_plugin::Cancel,status);
            if (R_SUCCEEDED(rc)) rc = readStatus(&plugin,status);
            message = R_FAILED(rc) ? "Cancel failed. Check the active package before launching." : nullptr;
            redraw = true;
        }
        if (R_SUCCEEDED(rc) && status.state != sloperina_plugin::Armed && (down & HidNpadButton_Y)) {
            const char* error = nullptr;
            if (available) {
                update_message = "Downloading and verifying update...";
                draw(status,rc,message,update_message,available); consoleUpdate(nullptr);
                if (updater::install(manifest,error))
                    update_message = "Updated. Restart the console for the new plugin, then reopen the launcher and press A.";
                else update_message = error;
                available = false;
            } else if (!updater::check(manifest,error)) update_message = error;
            else if (updater::newer(manifest)) {
                update_message = "Update available. Press Y again to install.";
                available = true;
            } else update_message = "Already on the latest published version.";
            redraw = true;
        }
        if (redraw) { draw(status,rc,message,update_message,available); redraw = false; }
        consoleUpdate(nullptr);
    }
    if (serviceIsActive(&plugin)) serviceClose(&plugin);
    if (serviceIsActive(&hen)) serviceClose(&hen);
    consoleExit(nullptr);
    return 0;
}
