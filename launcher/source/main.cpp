// SPDX-License-Identifier: GPL-2.0-only
#include <switch.h>
#include <kaihen.h>
#include <switch/crypto/sha256.h>
#include <inttypes.h>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../../plugin/source/protocol.hpp"
#include "../../plugin/source/profiles.hpp"
#include "package.hpp"
#include "updater.hpp"

namespace {
constexpr u64 Program = 0x0400486024dec000ull;
constexpr Result BadGame = MAKERESULT(Module_Libnx, LibnxError_BadInput);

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

Result inspectStorage(Handle root, u8 storage, const sloperina_profile::Profile*& found) {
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
    u8 header[0x100] = {}, npdm[1828] = {}, sha[32] = {}, expected[32] = {};
    rc = readExact(&fs,"/main",header,sizeof(header),false);
    const sloperina_profile::Profile* profile = nullptr;
    if (R_SUCCEEDED(rc)) {
        profile = sloperina_profile::forBuild(header+0x40);
        sha256CalculateHash(sha,header,sizeof(header));
        if (std::memcmp(header,"NSO0",4) || !profile ||
            !sloperina_profile::decodeHex(profile->header_sha,expected,32) ||
            std::memcmp(sha,expected,32)) rc = BadGame;
    }
    if (R_SUCCEEDED(rc)) rc = readExact(&fs,"/main.npdm",npdm,sizeof(npdm),true);
    if (R_SUCCEEDED(rc)) {
        sha256CalculateHash(sha,npdm,sizeof(npdm));
        if (!sloperina_profile::decodeHex(profile->members[1].sha,expected,32) ||
            std::memcmp(sha,expected,32)) rc = BadGame;
    }
    fsFsClose(&fs);
    if (R_SUCCEEDED(rc)) found = profile;
    return rc;
}

Result inspectGame(Service* hen, const sloperina_profile::Profile*& found) {
    found = nullptr;
    Handle root = INVALID_HANDLE;
    Result rc = henGetLoaderRoot(hen,&root);
    if (R_FAILED(rc)) return rc;
    Result last = BadGame;
    for (u8 storage : {u8(NcmStorageId_BuiltInUser),u8(NcmStorageId_SdCard),u8(NcmStorageId_GameCard)}) {
        const Result candidate = inspectStorage(root,storage,found);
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
          const char* update_message, bool update_available,
          const sloperina_profile::Profile* detected) {
    std::printf("\x1b[2J\x1b[HSloperina GZ | OoT 1.0.0 / 1.1.1\n\n");
    if (detected) std::printf("Detected installed OoT %s.\n",detected->version);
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
    const sloperina_profile::Profile* detected = nullptr;
    while (appletMainLoop()) {
        padUpdate(&pad);
        const u64 down = padGetButtonsDown(&pad);
        if (down & HidNpadButton_Plus) break;
        if (R_SUCCEEDED(rc) && status.state != sloperina_plugin::Armed && (down & HidNpadButton_A)) {
            message = "Checking OoT and building your private package on SD...";
            draw(status,rc,message,update_message,available,detected); consoleUpdate(nullptr);
            const Result game_rc = inspectGame(&hen,detected);
            const char* package_error = nullptr;
            if (R_FAILED(game_rc))
                message = game_rc == BadGame ? "Unsupported OoT build. This release supports 1.0.0 and 1.1.1."
                                             : "Could not inspect the installed OoT game.";
            else if (!package::ensure(&hen, *detected, package_error)) message = package_error;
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
                draw(status,rc,message,update_message,available,detected); consoleUpdate(nullptr);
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
        if (redraw) { draw(status,rc,message,update_message,available,detected); redraw = false; }
        consoleUpdate(nullptr);
    }
    if (serviceIsActive(&plugin)) serviceClose(&plugin);
    if (serviceIsActive(&hen)) serviceClose(&hen);
    consoleExit(nullptr);
    return 0;
}
