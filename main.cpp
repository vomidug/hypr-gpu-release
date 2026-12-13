// gpu-release: adds `hyprctl gpurelease /dev/dri/cardN` and `hyprctl gpurelease xwayland` (restart Xwayland).
// Hyprland 0.57 keeps a strong reference to every GPU in its drm-lease protocol, so after a udev "remove" event
// aquamarine forgets the card but its file descriptors stay open and the driver cannot be unloaded (VFIO).
// Dropping the lease object for that card lets the backend be destroyed for real. Used by the gpu script next to this file.
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/protocols/DRMLease.hpp>
#include <hyprland/src/xwayland/XWayland.hpp>
#include <hyprland/src/Compositor.hpp>
#include <aquamarine/backend/DRM.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <fcntl.h>
#include <filesystem>
#include <unistd.h>

static HANDLE                     g_handle = nullptr;
static SP<IPC::Socket1::SCommand> g_cmd;

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

// Xwayland does not survive losing the lease object, and Hyprland does not always notice. Same steps as CXWM::onEvent.
static std::string restartXWayland() {
    if (!g_pXWayland || !g_pXWayland->enabled())
        return "xwayland is off";

    g_pEventLoopManager->doLater([]() {
        g_pXWayland->m_wm.reset();
        g_pXWayland->m_server.reset();
        g_pXWayland = makeUnique<CXWayland>(true);
    });
    return "ok";
}

// NVIDIA's EGL library opens the card once per process and never closes it. After the backend is gone nothing uses those
// descriptors, so point them at /dev/null: the kernel sees the card as free and the fd numbers are not reused by others.
static std::string neutralizeFDs(const std::string& renderNode) {
    const int NUL = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (NUL < 0)
        return "cannot open /dev/null";

    std::vector<int> fds;
    std::error_code  ec;
    for (const auto& e : std::filesystem::directory_iterator("/proc/self/fd", ec)) {
        const auto TARGET = std::filesystem::read_symlink(e.path(), ec).string();
        if (!ec && (TARGET.starts_with("/dev/nvidia") || TARGET == renderNode))
            fds.emplace_back(std::stoi(e.path().filename().string()));
    }

    for (const int FD : fds)
        dup3(NUL, FD, O_CLOEXEC);
    close(NUL);
    return "ok, " + std::to_string(fds.size()) + " closed";
}

// aquamarine's gpuRemove handler erases the backend and then keeps using it: if that was the last reference, it is a
// use-after-free. Hold one from before the "remove" event until after it ("drop").
static std::vector<SP<Aquamarine::IBackendImplementation>> g_held;

static std::string holdBackend(const std::string& card) {
    for (const auto& impl : g_pCompositor->m_aqBackend->getImplementations()) {
        if (impl->type() != Aquamarine::AQ_BACKEND_DRM || sc<Aquamarine::CDRMBackend*>(impl.get())->gpuName != card)
            continue;
        g_held.emplace_back(impl);
    }
    return "ok, held " + std::to_string(g_held.size());
}

static std::string releaseCard(std::string request) {
    const auto  SPACE = request.find_last_of(' ');
    const auto  CARD  = SPACE == std::string::npos ? std::string{} : request.substr(SPACE + 1);
    std::string known;

    if (CARD == "drop") {
        g_held.clear();
        return "ok";
    }

    if (request.contains(" hold "))
        return holdBackend(CARD);

    if (CARD == "xwayland")
        return restartXWayland();

    if (CARD.starts_with("/dev/dri/renderD"))
        return neutralizeFDs(CARD);

    for (auto it = PROTO::lease.begin(); it != PROTO::lease.end(); ++it) {
        if (it->first == CARD) {
            PROTO::lease.erase(it);
            return "ok";
        }
        known += " " + it->first;
    }

    return "no lease for '" + CARD + "', known:" + known;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    g_handle = handle;

    if (std::string{__hyprland_api_get_hash()} != __hyprland_api_get_client_hash())
        throw std::runtime_error("[gpu-release] built for another Hyprland version, rebuild it");

    g_cmd = HyprlandAPI::registerHyprCtlCommand(handle, IPC::Socket1::SCommand{.name    = "gpurelease",
                                                                              .match   = IPC::Socket1::COMMAND_MATCH_PREFIX,
                                                                              .handler = [](const IPC::Socket1::SRequest& req) -> IPC::Socket1::SResponse { return releaseCard(req.command); }});
    return {"gpu-release", "Lets a GPU go for VFIO passthrough", "vomidug", "1.0"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    HyprlandAPI::unregisterHyprCtlCommand(g_handle, g_cmd);
}
