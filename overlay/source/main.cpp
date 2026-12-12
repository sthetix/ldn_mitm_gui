#define TESLA_INIT_IMPL // If you have more than one file using the tesla header, only define this in the main one
#include <tesla.hpp>    // The Tesla Header
#include "ldn.h"

#include <arpa/inet.h>
#include <cstdio>
#include <cstring>

enum class State {
    Uninit,
    Error,
    Loaded,
};

Service g_ldnSrv;
LdnMitmConfigService g_ldnConfig;
State g_state;
bool g_ldnSrvOpen = false;
bool g_configOpen = false;
char g_version[32] = "unknown";
char g_ams[48];
char g_firmware[32];
char g_ip[32];

namespace {

    void LoadSystemInfo() {
        std::snprintf(g_ams, sizeof(g_ams), "Atmosphere unknown");
        u64 amsVersion = 0;
        char mode = '?';
        if (R_SUCCEEDED(splInitialize())) {
            u64 emummcType = 0;
            if (R_SUCCEEDED(splGetConfig(static_cast<SplConfigItem>(65000), &amsVersion))) {
                if (R_SUCCEEDED(splGetConfig(static_cast<SplConfigItem>(65007), &emummcType))) {
                    mode = emummcType != 0 ? 'E' : 'S';
                }
                std::snprintf(g_ams, sizeof(g_ams), "%u.%u.%u %c",
                    static_cast<unsigned>((amsVersion >> 56) & 0xFF),
                    static_cast<unsigned>((amsVersion >> 48) & 0xFF),
                    static_cast<unsigned>((amsVersion >> 40) & 0xFF),
                    mode);
            }
            splExit();
        }

        const u32 hosVersion = hosversionGet();
        std::snprintf(g_firmware, sizeof(g_firmware), "%u.%u.%u",
            HOSVER_MAJOR(hosVersion), HOSVER_MINOR(hosVersion), HOSVER_MICRO(hosVersion));

        std::snprintf(g_ip, sizeof(g_ip), "No network");
        if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
            u32 address = 0;
            if (R_SUCCEEDED(nifmGetCurrentIpAddress(&address)) && address != 0) {
                const u32 host = ntohl(address);
                std::snprintf(g_ip, sizeof(g_ip), "%u.%u.%u.%u",
                    (host >> 24) & 0xFF, (host >> 16) & 0xFF, (host >> 8) & 0xFF, host & 0xFF);
            }
            nifmExit();
        }
    }

}

class EnabledToggleListItem : public tsl::elm::ToggleListItem {
public:
    EnabledToggleListItem() : ToggleListItem("Enabled", false) {
        u32 enabled;
        Result rc;

        rc = ldnMitmGetEnabled(&g_ldnConfig, &enabled);
        if (R_FAILED(rc)) {
            g_state = State::Error;
        }

        this->setState(enabled);

        this->setStateChangedListener([](bool enabled) {
            Result rc = ldnMitmSetEnabled(&g_ldnConfig, enabled);
            if (R_FAILED(rc)) {
                g_state = State::Error;
            }
        });
    }
};

class LoggingToggleListItem : public tsl::elm::ToggleListItem {
public:
    LoggingToggleListItem() : ToggleListItem("Logging", false) {
        u32 enabled;
        Result rc;

        rc = ldnMitmGetLogging(&g_ldnConfig, &enabled);
        if (R_FAILED(rc)) {
            g_state = State::Error;
        }

        this->setState(enabled);

        this->setStateChangedListener([](bool enabled) {
            Result rc = ldnMitmSetLogging(&g_ldnConfig, enabled);
            if (R_FAILED(rc)) {
                g_state = State::Error;
            }
        });
    }
};

class ExportLogListItem : public tsl::elm::ListItem {
public:
    ExportLogListItem() : ListItem("Export log", "Press A") {
        this->setClickListener([this](u64 keys) {
            if (!(keys & HidNpadButton_A)) {
                return false;
            }

            u64 size = 0;
            const Result rc = ldnMitmSaveLogToFile(&g_ldnConfig, &size);

            char text[64];
            if (R_SUCCEEDED(rc)) {
                std::snprintf(text, sizeof(text), "Done (%llu B)", static_cast<unsigned long long>(size));
            } else {
                std::snprintf(text, sizeof(text), "Failed 0x%08x", rc);
            }
            this->setValue(text);
            return true;
        });
    }
};

class MainGui : public tsl::Gui {
public:
    MainGui() { }

    virtual tsl::elm::Element* createUI() override {
        auto frame = new tsl::elm::OverlayFrame("ldn_mitm", g_version);
        auto list = new tsl::elm::List();

        if (g_state == State::Error) {
            list->addItem(new tsl::elm::CategoryHeader("Status"));
            list->addItem(new tsl::elm::ListItem("ldn_mitm is not loaded", "error"));
            list->addItem(new tsl::elm::ListItem("Install the sysmodule and reboot", ""));

            list->addItem(new tsl::elm::CategoryHeader("System"));
            list->addItem(new tsl::elm::ListItem("Atmosphere", g_ams));
            list->addItem(new tsl::elm::ListItem("Firmware", g_firmware));
            list->addItem(new tsl::elm::ListItem("Network", g_ip));
        } else if (g_state == State::Uninit) {
            list->addItem(new tsl::elm::ListItem("wrong state"));
        } else {
            list->addItem(new tsl::elm::CategoryHeader("Status"));
            list->addItem(new EnabledToggleListItem());
            list->addItem(new LoggingToggleListItem());

            list->addItem(new tsl::elm::CategoryHeader("System"));
            list->addItem(new tsl::elm::ListItem("Sysmodule", g_version));
            list->addItem(new tsl::elm::ListItem("Atmosphere", g_ams));
            list->addItem(new tsl::elm::ListItem("Firmware", g_firmware));
            list->addItem(new tsl::elm::ListItem("Network", g_ip));

            list->addItem(new tsl::elm::CategoryHeader("Actions"));
            list->addItem(new ExportLogListItem());
        }

        frame->setContent(list);

        return frame;
    }

    // Called once every frame to update values
    virtual void update() override {

    }

    // Called once every frame to handle inputs not handled by other UI elements
    virtual bool handleInput(u64 keysDown, u64 keysHeld, const HidTouchState &touchPos, HidAnalogStickState joyStickPosLeft, HidAnalogStickState joyStickPosRight) override {
        return false;
    }
};

class Overlay : public tsl::Overlay {
public:
    virtual void initServices() override {
        g_state = State::Uninit;
        tsl::hlp::doWithSmSession([&] {
            Result rc;

            rc = smGetService(&g_ldnSrv, "ldn:u");
            if (R_FAILED(rc)) {
                g_state = State::Error;
                return;
            }
            g_ldnSrvOpen = true;

            rc = ldnMitmGetConfigFromService(&g_ldnSrv, &g_ldnConfig);
            if (R_FAILED(rc)) {
                g_state = State::Error;
                return;
            }
            g_configOpen = true;

            rc = ldnMitmGetVersion(&g_ldnConfig, g_version);
            if (R_FAILED(rc)) {
                strcpy(g_version, "Error");
            }

            g_state = State::Loaded;
        });

        LoadSystemInfo();
    }
    virtual void exitServices() override {
        if (g_configOpen) {
            serviceClose(&g_ldnConfig.s);
            g_configOpen = false;
        }
        if (g_ldnSrvOpen) {
            serviceClose(&g_ldnSrv);
            g_ldnSrvOpen = false;
        }
    }

    virtual void onShow() override {}    // Called before overlay wants to change from invisible to visible state
    virtual void onHide() override {}    // Called before overlay wants to change from visible to invisible state

    virtual std::unique_ptr<tsl::Gui> loadInitialGui() override {
        return initially<MainGui>();  // Initial Gui to load. It's possible to pass arguments to it's constructor like this
    }
};

int main(int argc, char **argv) {
    return tsl::loop<Overlay, tsl::impl::LaunchFlags::None>(argc, argv);
}
