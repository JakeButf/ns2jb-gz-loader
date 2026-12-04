// SPDX-License-Identifier: GPL-2.0-only
#include <switch.h>
#include <kaihen.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "ui_policy.hpp"
#include "updater.hpp"

namespace {
constexpr u64 PollIntervalNs = 250000000ull;

const char* stateName(u32 state) {
    switch (state) {
    case SloperinaTest_Idle: return "Check files";
    case SloperinaTest_Preparing: return "Checking files";
    case SloperinaTest_Ready: return "Finishing checks";
    case SloperinaTest_Armed: return "Launch enabled";
    case SloperinaTest_Launching: return "Launch in progress";
    case SloperinaTest_Running: return "Launch in progress";
    case SloperinaTest_Completed: return "Session ended";
    case SloperinaTest_Failed: return "Launch stopped";
    case SloperinaTest_RecoveryRequired: return "Needs attention";
    default: return "Unknown state";
    }
}

void launchInstructions() {
    printf("The next normal OoT launch loads Sloperina. There is no launch deadline.\n");
    printf("  1. HOME -> highlight OoT -> X -> Close.\n");
    printf("  2. Open OoT normally, without holding a button.\n\n");
    printf("R still opens the homebrew menu.\n");
    printf("In game: R + push the right stick down opens Sloperina.\n");
}

void draw(const SloperinaTestStatus* status, Result transportResult,
          const char* message, bool uncertain, bool pending, u64 callerPid,
          bool details, const char* updateMessage, bool updateAvailable) {
    printf("\x1b[2J\x1b[HSloperina GZ\nOcarina of Time 1.0.0\n\n");
    if (uncertain) printf("Launch stopped: status could not be confirmed.\n");
    else if (pending) printf("Please wait...\n");
    else if (status) printf("%s\n", stateName(status->state));
    if (status && R_FAILED(status->result))
        printf("Launcher error: 0x%08" PRIx32 "\n", status->result);
    if (R_FAILED(transportResult))
        printf("Request error: 0x%08" PRIx32 "\n", transportResult);
    printf("\n");

    if (uncertain) {
        printf("%s\n", message);
        printf("Use HOME to close OoT. No more launch commands will be sent.\n");
        printf("PLUS is unavailable until this app is closed.\n");
    } else if (pending) {
        printf("%s\nWaiting for confirmation; controls are paused.\n", message);
    } else if (!status) {
        printf("%s\n\nPLUS: Back to homebrew menu\n", message);
    } else {
        const bool owned = status->owner_pid == callerPid && callerPid != 0;
        if (!owned && (status->state == SloperinaTest_Preparing ||
                       status->state == SloperinaTest_Ready)) {
            printf("This launch belongs to another app session.\n");
            printf("Use HOME to close OoT, then reopen the homebrew menu.\n");
        } else switch (status->state) {
        case SloperinaTest_Idle:
        case SloperinaTest_Completed:
        case SloperinaTest_Failed:
            printf("A: Check files\n\n");
            printf("Checks your installed game version and Sloperina files.\n");
            break;
        case SloperinaTest_Preparing:
            printf("Keep this app open while the files are checked.\nB: Cancel\n");
            break;
        case SloperinaTest_Ready:
            printf("Finishing verification...\nB: Cancel\n");
            break;
        case SloperinaTest_Armed:
            printf("One OoT launch is ready.\n\n");
            launchInstructions();
            printf("\nB: Cancel\n");
            break;
        case SloperinaTest_Launching:
        case SloperinaTest_Running:
        case SloperinaTest_RecoveryRequired:
            printf("Do not repeat the launch.\n");
            printf("Use HOME if you need to close the game.\n");
            break;
        default:
            break;
        }
        if (test_ui::safeExit(status, false))
            printf("\nPLUS: Back to homebrew menu (keeps OoT open)\n");
    }

    if (updateMessage) printf("\n%s\n", updateMessage);
    if (updateAvailable) printf("Y: Install the checked update\n");
    else if (status && (status->state == SloperinaTest_Idle ||
                        status->state == SloperinaTest_Completed ||
                        status->state == SloperinaTest_Failed))
        printf("Y: Check GitHub for loader and Sloperina updates\n");
    printf("\nX: %s details\n", details ? "Hide" : "Show");
    if (details) {
        printf("\n--- Details ---\nProgram: 0400486024DEC000\n");
        printf("Request result: 0x%08" PRIx32 "\n", transportResult);
        if (status) {
            printf("State: %" PRIu32 "   Generation: %" PRIu64 "\n", status->state, status->generation);
            printf("Native result: 0x%08" PRIx32 "   HEN phase: %" PRIu32 "\n", status->result, status->game_phase);
            printf("Verified bytes: %" PRIu64 " / %" PRIu64 "   File: %" PRIu32 "\n",
                   status->processed, status->total, status->file_index);
            printf("Owner PID: %" PRIu64 "   This PID: %" PRIu64 "\n", status->owner_pid, callerPid);
            if (status->state == SloperinaTest_Running)
                printf("Package handoff does not confirm Sloperina initialization.\n");
        } else printf("No confirmed current status.\n");
    }
}

Result readStatus(Service* hen, SloperinaTestStatus* status) {
    *status = {};
    return serviceDispatchOut(hen, SloperinaTestCommand_Status, *status);
}

Result sendAction(Service* hen, test_ui::Action action, u64 generation) {
    u32 command = 0;
    switch (action) {
    case test_ui::Action::Prepare: command = SloperinaTestCommand_Prepare; break;
    case test_ui::Action::Cancel: command = SloperinaTestCommand_Cancel; break;
    default: return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    }
    const SloperinaTestRequest request = {
        SloperinaTestMagic, SloperinaTestVersion, generation,
    };
    return serviceDispatchIn(hen, command, request);
}
} // namespace

int main(int argc, char** argv) {
    NX_IGNORE_ARG(argc);
    NX_IGNORE_ARG(argv);
    if (!consoleInit(nullptr)) return 1;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    Service ro = {}, hen = {};
    u64 callerPid = 0;
    Result rc = svcGetProcessId(&callerPid, CUR_PROCESS_HANDLE);
    if (R_SUCCEEDED(rc)) rc = kaihenGetRoSession(&ro);
    if (R_SUCCEEDED(rc)) rc = kaihenOpenHomebrewSession(&ro, &hen);
    bool connected = R_SUCCEEDED(rc);
    bool valid = false, uncertain = false, mutationSent = false, pending = false;
    bool redraw = true, details = false;
    bool updateAvailable = false;
    updater::Manifest updateManifest;
    const char* updateMessage = nullptr;
    SloperinaTestStatus status = {};
    const char* message = connected ? "Connecting to launcher..."
        : "The required kaiHEN session is unavailable. Reopen from the homebrew menu.";
    u64 lastStatusNs = 0, nextPollNs = 0;

    while (appletMainLoop()) {
        const u64 nowNs = armTicksToNs(armGetSystemTick());
        if (connected && nowNs >= nextPollNs) {
            nextPollNs = nowNs + PollIntervalNs;
            SloperinaTestStatus fresh = {};
            const Result poll = readStatus(&hen, &fresh);
            if (R_FAILED(poll) || !test_ui::validStatus(fresh)) {
                rc = R_FAILED(poll) ? poll : MAKERESULT(Module_Libnx, LibnxError_BadInput);
                uncertain = uncertain || mutationSent;
                valid = false;
                // No reconnect or automatic command retry. A failed protocol
                // check before mutation is an unsupported setup, safe to exit.
                connected = false;
                message = mutationSent ? "The launch state could not be confirmed."
                    : "This app needs its matching kaiHEN launcher build.";
                redraw = true;
            } else {
                if (!valid || memcmp(&fresh, &status, sizeof(status)) != 0) redraw = true;
                status = fresh;
                valid = true;
                pending = false;
                lastStatusNs = nowNs;
                if (status.state == SloperinaTest_RecoveryRequired) uncertain = true;
                if (!mutationSent) message = "Connected.";
            }
        }

        padUpdate(&pad);
        const u64 down = padGetButtonsDown(&pad);
        // Details is presentation only, including while commands are paused.
        if (down & HidNpadButton_X) { details = !details; redraw = true; }
        const bool mayUpdate = valid && !uncertain && !pending &&
            (status.state == SloperinaTest_Idle || status.state == SloperinaTest_Completed ||
             status.state == SloperinaTest_Failed);
        if ((down & HidNpadButton_Y) && mayUpdate) {
            if (updateAvailable) {
                printf("\nDownloading and verifying update...\n");
                consoleUpdate(nullptr);
                const char* error = nullptr;
                if (updater::install(updateManifest, error))
                    updateMessage = "Updated on SD. Restart the console to load the new loader. Reopen this launcher to use its new version.";
                else updateMessage = error;
                updateAvailable = false;
            } else {
                printf("\nChecking GitHub...\n");
                consoleUpdate(nullptr);
                const char* error = nullptr;
                if (!updater::check(updateManifest, error)) updateMessage = error;
                else if (updater::newer(updateManifest)) {
                    updateMessage = "An update is available. Press Y again to download and install it.";
                    updateAvailable = true;
                } else updateMessage = "Already on the latest published version.";
            }
            redraw = true;
        }
        u32 buttons = 0;
        if (down & HidNpadButton_A) buttons |= test_ui::A;
        if (down & HidNpadButton_B) buttons |= test_ui::B;
        if (down & HidNpadButton_Plus) buttons |= test_ui::Plus;
        const auto action = test_ui::chooseAction(valid ? &status : nullptr,
            buttons, callerPid, uncertain || pending, nowNs, lastStatusNs);
        if (action == test_ui::Action::Exit) break;
        if (action != test_ui::Action::None) {
            mutationSent = true;
            rc = sendAction(&hen, action, status.generation);
            if (R_FAILED(rc)) {
                uncertain = true;
                message = "The command did not complete successfully. It will not be retried.";
            } else {
                // Disable another action until a subsequent scheduled read
                // confirms its resulting state and generation.
                valid = false;
                pending = true;
                message = action == test_ui::Action::Prepare ? "Checking files..."
                    : "Cancelling launch...";
            }
            redraw = true;
        }
        if (redraw) {
            draw(valid ? &status : nullptr, rc, message, uncertain, pending, callerPid,
                 details, updateMessage, updateAvailable && mayUpdate);
            redraw = false;
        }
        consoleUpdate(nullptr);
    }
    if (serviceIsActive(&hen)) serviceClose(&hen);
    // ro is a borrowed service override and must not be closed.
    consoleExit(nullptr);
    return 0;
}
