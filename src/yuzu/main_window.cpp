// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// Static Qt on macOS doesn't use Vulkan
// Other platforms do, and thus have conflicting VulkanMemoryAllocator symbols
#include "core/launch_params.h"
#if defined(QT_STATICPLUGIN) && !defined(__APPLE__)
#undef VMA_IMPLEMENTATION
#endif

#include <cstdlib>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QLocale>
#include <QProcess>
#include <QSysInfo>
#include <QVBoxLayout>
#include <boost/algorithm/string/split.hpp>
#include "common/fs/path_util.h"
#include "common/game_presets.h"
#include "common/settings.h"
#include "common/settings_enums.h"
#ifdef _WIN32
#include "common/windows/power_mode.h"
#endif
#include "frontend_common/settings_generator.h"
#include "render/performance_overlay.h"
#include "yuzu/fritchii/fritchii_ui.h"
#include "yuzu/fritchii/game_controls.h"
#include "yuzu/fritchii/home.h"
#include "yuzu/fritchii/saves_window.h"
#ifdef HAS_RESHADE
#include "configuration/configure_post_processing.h"
#include "video_core/post_processing/fx_preset.h"
#endif
#include "updater/update_dialog.h"

#include "common/fs/ryujinx_compat.h"
#include "main_window.h"
#include "network/network.h"
#include "qt_common/discord/discord.h"
#include "ui_main.h"

// Other Yuzu stuff //
#include "debugger/console.h"
#include "debugger/controller.h"

#include "about_dialog.h"
#include "data_dialog.h"
#include "nx2_switches_dialog.h"
#include "deps_dialog.h"
#include "install_dialog.h"

#include "bootmanager.h"
#include "loading_screen.h"
#include "qt_common/util/vk.h"
#include "ryujinx_dialog.h"
#include "set_play_time_dialog.h"
#include "util/util.h"
#include "yuzu/util/rounded_popups.h"
#include "yuzu/util/cheezy_theme.h"
#include "yuzu/util/menu_sounds.h"
#include "yuzu/util/fit_window.h"
#include "yuzu/game/game_list.h"
#include "yuzu/nup_dialogs.h"
#include "yuzu/recommended_settings_dialog.h"
#include "yuzu/shader_warm_dialog.h"
#include "video_core/shader_warm/shader_warm_builder.h"
#ifdef LICHII_NX_TOOLS
#include "core/file_sys/registered_cache.h"
#include "yuzu/nx_tools.h"
#endif

#include "applets/qt_amiibo_settings.h"
#include "applets/qt_controller.h"
#include "applets/qt_error.h"
#include "applets/qt_profile_select.h"
#include "applets/qt_software_keyboard.h"
#include "applets/qt_web_browser.h"

#include "configuration/configure_dialog.h"
#include "configuration/configure_input.h"
#include "configuration/configure_per_game.h"
#include "configuration/configure_tas.h"

#include "util/clickable_label.h"
#include "util/controller_navigation.h"
#include "util/overlay_dialog.h"

#include "multiplayer/state.h"

// Qt Stuff //
#define QT_NO_OPENGL

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#include <QStyleHints>
#endif

#include <QActionGroup>
#include <QCheckBox>
#include <QDialog>
#include <QFontDatabase>
#include <QListWidget>
#include <QTabWidget>
#include <QDialogButtonBox>
#include <QLabel>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QClipboard>
#include <QDesktopServices>
#include <QColorDialog>
#include <QPainter>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QInputDialog>
#include <QMimeData>
#include <QPalette>
#include <QProgressDialog>
#include <QScreen>
#include <QShortcut>
#include <QStatusBar>
#include <QtConcurrentRun>

#ifdef __APPLE__
#include "util/macos_sleep.h"
#endif

// Qt Common //
#include "qt_common/config/shared_translation.h"
#include "qt_common/config/uisettings.h"

#include "qt_common/abstract/frontend.h"

#include "qt_common/qt_common.h"
#include "qt_common/qt_string_lookup.h"

#include "qt_common/util/content.h"
#include "qt_common/util/fs.h"
#include "qt_common/util/meta.h"
#include "qt_common/util/mod.h"
#include "qt_common/util/path.h"

#include "qt_common/render/emu_thread.h"

// These are wrappers to avoid the calls to CreateDirectory and CreateFile because of the Windows
// defines.
static FileSys::VirtualDir VfsFilesystemCreateDirectoryWrapper(const std::string& path,
                                                               FileSys::OpenMode mode) {
    return QtCommon::vfs->CreateDirectory(path, mode);
}

static FileSys::VirtualFile VfsDirectoryCreateFileWrapper(const FileSys::VirtualDir& dir,
                                                          const std::string& path) {
    return dir->CreateFile(path);
}

// Frontend //
#include "frontend_common/play_time_manager.h"

#ifdef ENABLE_UPDATE_CHECKER
#include "frontend_common/update_checker.h"
#include "frontend_common/update_installer.h"
#endif

// Common //
#include "common/fs/fs.h"
#include "common/logging.h"
#include "common/memory_detect.h"
#include "common/scm_rev.h"

#include <filesystem>
#include <fstream>
#include "common/scope_exit.h"
#include "common/string_util.h"

#ifdef ARCHITECTURE_x86_64
#include "common/cpu_features.h"
#endif

// Core //
#include "core/frontend/applets/general.h"
#include "core/frontend/applets/mii_edit.h"
#include "core/frontend/applets/software_keyboard.h"

#include "core/hle/kernel/k_process.h"
#include "core/hle/service/acc/profile_manager.h"
#include "core/hle/service/am/applet_manager.h"
#include "core/hle/service/am/frontend/applet_web_browser_types.h"

#include "core/file_sys/card_image.h"
#include "core/file_sys/common_funcs.h"
#include "core/file_sys/nup_writer.h"
#include "core/file_sys/romfs.h"
#include "core/file_sys/savedata_factory.h"
#include "core/loader/nx.h"

#include "core/tools/renderdoc.h"

#include "core/perf_stats.h"

#include "core/crypto/key_manager.h"

// Input //
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "input_common/drivers/virtual_amiibo.h"

// Video Core //
#include "video_core/gpu.h"
// The status bar's shader count (vulkan_pipeline_binary_cache.h). Declared here: that header
// brings in Vulkan's X11 headers on Linux, whose macros (KeyPress, None, Bool...) break Qt's.
namespace Vulkan::PipelineBinaryCache {
[[nodiscard]] int PipelinesCompiling();
} // namespace Vulkan::PipelineBinaryCache
#include "video_core/nx2_debug_control.h"
#include "video_core/renderer_base.h"
#include "video_core/shader_notify.h"

#include <SDL3/SDL.h>

#include <boost/container/flat_set.hpp>

// Platform stuff //
#include <boost/container/flat_set.hpp>

#ifdef __APPLE__
#include <unistd.h> // for chdir
#endif

#ifdef __unix__

#include <csignal>
#include <QSocketNotifier>
#include <sys/socket.h>
#include "qt_common/gui_settings.h"

#endif

#include "qt_common/gamemode.h"

#ifdef _WIN32
#include "common/windows/timer_resolution.h"
#include "core/core_timing.h"

#include <QPlatformSurfaceEvent>
#include <QSettings>
#include <dwmapi.h>
#include <windows.h>
#ifdef _MSC_VER
#pragma comment(lib, "Dwmapi.lib")
#endif

static inline void ApplyWindowsTitleBarDarkMode(HWND hwnd, bool enabled) {
    if (!hwnd)
        return;
    BOOL val = enabled ? TRUE : FALSE;
    // 20 = Win11/21H2+
    if (SUCCEEDED(DwmSetWindowAttribute(hwnd, 20, &val, sizeof(val))))
        return;
    // 19 = pre-21H2
    DwmSetWindowAttribute(hwnd, 19, &val, sizeof(val));
}

static inline void ApplyDarkToTopLevel(QWidget* w, bool on) {
    if (!w || !w->isWindow())
        return;
    ApplyWindowsTitleBarDarkMode(reinterpret_cast<HWND>(w->winId()), on);
}

namespace {
struct TitlebarFilter final : QObject {
    bool dark;
    explicit TitlebarFilter(bool is_dark) : QObject(qApp), dark(is_dark) {}

    void setDark(bool is_dark) {
        dark = is_dark;
    }

    void onFocusChanged(QWidget*, QWidget* now) {
        if (now)
            ApplyDarkToTopLevel(now->window(), dark);
    }

    bool eventFilter(QObject* obj, QEvent* ev) override {
        if (auto* w = qobject_cast<QWidget*>(obj)) {
            switch (ev->type()) {
            case QEvent::WinIdChange:
            case QEvent::Show:
            case QEvent::ShowToParent:
            case QEvent::WindowStateChange:
            case QEvent::ZOrderChange:
                ApplyDarkToTopLevel(w, dark);
                break;
            default:
                break;
            }
        }
        return QObject::eventFilter(obj, ev);
    }
};

static TitlebarFilter* g_filter = nullptr;
static QMetaObject::Connection g_focusConn;

} // namespace

static void ApplyGlobalDarkTitlebar(bool is_dark) {
    if (!g_filter) {
        g_filter = new TitlebarFilter(is_dark);
        qApp->installEventFilter(g_filter);
        g_focusConn = QObject::connect(qApp, &QApplication::focusChanged, g_filter,
                                       &TitlebarFilter::onFocusChanged);
    } else {
        g_filter->setDark(is_dark);
    }
    for (QWidget* w : QApplication::topLevelWidgets())
        ApplyDarkToTopLevel(w, is_dark);
}

static void RemoveTitlebarFilter() {
    if (!g_filter)
        return;
    qApp->removeEventFilter(g_filter);
    QObject::disconnect(g_focusConn);
    g_filter->deleteLater();
    g_filter = nullptr;
}

#endif

#ifdef YUZU_CRASH_DUMPS
#include "yuzu/breakpad.h"
#endif

using namespace Common::Literals;

#include "qt_common/discord/discord.h"

#ifdef USE_DISCORD_PRESENCE
#include "qt_common/discord/discord_impl.h"
#endif

#ifdef QT_STATICPLUGIN
#include <QtPlugin>

#if defined(_WIN32)
Q_IMPORT_PLUGIN(QWindowsIntegrationPlugin);
#elif defined(__APPLE__)
Q_IMPORT_PLUGIN(QCocoaIntegrationPlugin)
#endif

#endif

#ifdef _WIN32
#include <windows.h>
extern "C" {
// tells Nvidia and AMD drivers to use the dedicated GPU by default on laptops with switchable
// graphics
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

constexpr int default_mouse_hide_timeout = 2500;
constexpr int default_input_update_timeout = 1;
constexpr int EmuThreadStopTimeoutMs = 10'000;

constexpr size_t CopyBufferSize = 1_MiB;

/**
 * "Callouts" are one-time instructional messages shown to the user. In the config settings, there
 * is a bitfield "callout_flags" options, used to track if a message has already been shown to the
 * user. This is 32-bits - if we have more than 32 callouts, we should retire and recycle old ones.
 */
enum class CalloutFlag : uint32_t {
    DRDDeprecation = 0x2,
};

const int MainWindow::max_recent_files_item;

namespace {

constexpr std::array<std::pair<u32, const char*>, 5> default_game_icon_sizes{
    std::make_pair(0, QT_TRANSLATE_NOOP("MainWindow", "None")),
    std::make_pair(32, QT_TRANSLATE_NOOP("MainWindow", "Small (32x32)")),
    std::make_pair(64, QT_TRANSLATE_NOOP("MainWindow", "Standard (64x64)")),
    std::make_pair(128, QT_TRANSLATE_NOOP("MainWindow", "Large (128x128)")),
    std::make_pair(256, QT_TRANSLATE_NOOP("MainWindow", "Full Size (256x256)")),
};

QString GetTranslatedGameIconSize(size_t index) {
    return QCoreApplication::translate("MainWindow", default_game_icon_sizes[index].second);
}

} // namespace

#ifndef _WIN32
// TODO(crueter): carboxyl does this, is it needed in qml?
inline static bool isDarkMode() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    return scheme == Qt::ColorScheme::Dark;
#else
    const QPalette defaultPalette;
    const auto text = defaultPalette.color(QPalette::WindowText);
    const auto window = defaultPalette.color(QPalette::Window);
    return text.lightness() > window.lightness();
#endif // QT_VERSION
}
#endif // _WIN32

MainWindow::MainWindow(bool has_broken_vulkan)
    : ui{std::make_unique<Ui::MainWindow>()},
      input_subsystem{std::make_shared<InputCommon::InputSubsystem>()}, user_data_migrator{this} {
    QtCommon::Init(this);
    // Every window and dialog fits the screen it opens on (small screens, high display scale).
    FitWindow::Install();
    // Menus, dropdown lists and tooltips: only their rounded shape, no square box behind it.
    RoundedPopups::Install();
    // Menu sounds: the hum plays while the game list shows and no game runs or loads.
    new MenuSounds(
        [this] {
            return !emulation_running && game_list != nullptr && game_list->isVisible() &&
                   !isMinimized() && (loading_screen == nullptr || !loading_screen->isVisible());
        },
        // The picked game's music: on the home screen, and while a game loads (shaders).
        [this] {
            const bool loading = loading_screen != nullptr && loading_screen->isVisible();
            const bool home = !emulation_running && game_list != nullptr &&
                              game_list->isVisible() && !isMinimized();
            return loading || home;
        },
        this);
    // CHEEZYEMU_LIST_ROMFS=<game file> (test): writes the game's RomFS files and sizes to
    // CHEEZYEMU_LIST_ROMFS_OUT, then closes (to find a game's music).
    if (const QByteArray list = qgetenv("CHEEZYEMU_LIST_ROMFS"); !list.isEmpty()) {
        QTimer::singleShot(1500, this, [this, game = QString::fromUtf8(list)] {
            const auto loader = Loader::GetLoader(
                *QtCommon::system,
                QtCommon::vfs->OpenFile(game.toStdString(), FileSys::OpenMode::Read));
            FileSys::VirtualFile image;
            if (loader) {
                loader->ReadRomFS(image);
            }
            const auto root = image ? FileSys::ExtractRomFS(image) : nullptr;
            std::string listing;
            std::function<void(const FileSys::VirtualDir&, const std::string&)> walk =
                [&](const FileSys::VirtualDir& dir, const std::string& prefix) {
                    for (const auto& file : dir->GetFiles()) {
                        listing += fmt::format("{}\t{}{}\n", file->GetSize(), prefix,
                                               file->GetName());
                    }
                    for (const auto& sub : dir->GetSubdirectories()) {
                        walk(sub, prefix + sub->GetName() + "/");
                    }
                };
            // CHEEZYEMU_ROMFS_FILE=<path in the RomFS>: that file's bytes instead.
            if (const QByteArray one = qgetenv("CHEEZYEMU_ROMFS_FILE"); root && !one.isEmpty()) {
                if (const auto file = root->GetFileRelative(one.toStdString())) {
                    const auto bytes = file->ReadAllBytes();
                    listing.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
                }
            } else if (root) {
                walk(root, "");
            }
            QFile out(QString::fromUtf8(qgetenv("CHEEZYEMU_LIST_ROMFS_OUT")));
            if (out.open(QIODevice::WriteOnly)) {
                out.write(listing.data(), static_cast<qint64>(listing.size()));
            }
            LOG_INFO(Frontend, "RomFS list: loader {}, image {}, {} bytes of listing",
                     loader != nullptr, image != nullptr, listing.size());
            close();
        });
    }
    // CHEEZYEMU_DIALOG_SHOT=<png> (test): opens Configure, saves a picture of it, closes it.
    // CHEEZYEMU_DIALOG_SHOT_OPEN=recommended opens the "Find Best Settings" question instead,
    // =properties:<game file> that game's Properties. CHEEZYEMU_DIALOG_SHOT_PAGE=<text> first
    // selects the list entry or tab with that text (a page of Configure, say "Graphics").
    if (const QByteArray shot = qgetenv("CHEEZYEMU_DIALOG_SHOT"); !shot.isEmpty()) {
        QTimer::singleShot(4000, this, [this, path = QString::fromUtf8(shot)] {
            const QString page = QString::fromUtf8(qgetenv("CHEEZYEMU_DIALOG_SHOT_PAGE"));
            if (!page.isEmpty()) {
                QTimer::singleShot(1500, this, [page] {
                    QWidget* const dialog = QApplication::activeModalWidget();
                    if (dialog == nullptr) {
                        return;
                    }
                    for (QListWidget* const list : dialog->findChildren<QListWidget*>()) {
                        const auto items = list->findItems(page, Qt::MatchFixedString);
                        if (!items.isEmpty()) {
                            list->setCurrentItem(items.front());
                        }
                    }
                    for (QTabWidget* const tabs : dialog->findChildren<QTabWidget*>()) {
                        for (int index = 0; index < tabs->count(); ++index) {
                            if (tabs->tabText(index).remove(QLatin1Char('&')) == page) {
                                tabs->setCurrentIndex(index);
                            }
                        }
                    }
                });
            }
            QTimer::singleShot(page.isEmpty() ? 2500 : 3500, this, [path] {
                if (QWidget* const dialog = QApplication::activeModalWidget()) {
                    const bool saved = dialog->grab().save(path);
                    LOG_INFO(Frontend, "Dialog shot: {}x{} at {},{} minimum {}x{} saved={}",
                             dialog->width(), dialog->height(), dialog->x(), dialog->y(),
                             dialog->minimumWidth(), dialog->minimumHeight(), saved);
                    dialog->close();
                }
            });
            const QString open = QString::fromUtf8(qgetenv("CHEEZYEMU_DIALOG_SHOT_OPEN"));
            if (open == QStringLiteral("menu")) {
                // A menu, opened over the window: its picture shows whether its corners are
                // see-through (RoundedPopups).
                ui->menu_Emulation->popup(mapToGlobal(QPoint(60, 40)));
                QTimer::singleShot(1500, this, [this, path] {
                    const bool saved = ui->menu_Emulation->grab().save(path);
                    LOG_INFO(Frontend, "Dialog shot: menu saved={} translucent={}", saved,
                             ui->menu_Emulation->testAttribute(Qt::WA_TranslucentBackground));
                    ui->menu_Emulation->close();
                    close();
                });
                return;
            }
            if (open == QStringLiteral("main")) {
                // The main window itself (game list, status bar), then close the app.
                QTimer::singleShot(1500, this, [this, path] {
                    const bool saved = grab().save(path);
                    LOG_INFO(Frontend, "Dialog shot: main window {}x{} saved={}", width(),
                             height(), saved);
                    close();
                });
                return;
            }
            if (open == QStringLiteral("recommended")) {
                OnApplyRecommendedSettings();
            } else if (open.startsWith(QStringLiteral("properties:"))) {
                OnGameListOpenPerGameProperties(open.mid(11).toStdString());
            } else {
                OnConfigure();
            }
        });
    }

    Common::FS::CreateEdenPaths();
    this->config = std::make_unique<QtConfig>();

    Common::Log::Filter filter;
    filter.ParseFilterString(Settings::values.log_filter.GetValue());
    Common::Log::SetGlobalFilter(filter);

    if (user_data_migrator.migrated) {
        // Sort-of hack whereby we only move the old dir if it's a subfolder of the user dir

        using namespace Common::FS;

        static constexpr const std::array<const EdenPath, 4> paths = {
            EdenPath::NANDDir, EdenPath::SDMCDir, EdenPath::DumpDir, EdenPath::LoadDir};

        for (const EdenPath& path : paths) {
            std::string str_path = Common::FS::GetEdenPathString(path);
            if (str_path.starts_with(user_data_migrator.selected_emu.get_user_dir())) {
                boost::replace_all(
                    str_path, user_data_migrator.selected_emu.lower_name().toStdString(), "eden");
                Common::FS::SetEdenPath(path, str_path);
            }
        }
    }

#ifdef __unix__
    SetupSigInterrupts();
#endif

    SetGamemodeEnabled(UISettings::values.enable_gamemode.GetValue());

    UISettings::RestoreWindowState(config);

    LoadTranslation();
    FrontendCommon::GenerateSettings();

    setAcceptDrops(true);
    ui->setupUi(this);
    statusBar()->hide();

    startup_icon_theme = QIcon::themeName();
    // fallback can only be set once, colorful theme icons are okay on both light/dark
    QIcon::setFallbackThemeName(QStringLiteral("colorful"));
    QIcon::setFallbackSearchPaths(QStringList(QStringLiteral(":/icons")));

    default_theme_paths = QIcon::themeSearchPaths();
    UpdateUITheme();

    SetDiscordEnabled(UISettings::values.enable_discord_presence.GetValue());
    discord_rpc->Update();

    play_time_manager = std::make_unique<PlayTime::PlayTimeManager>();

    InitializeWidgets();
    InitializeDebugWidgets();
    InitializeRecentFileMenuActions();
    InitializeHotkeys();

    SetDefaultUIGeometry();
    RestoreUIState();

    ConnectMenuEvents();
    ConnectWidgetEvents();

    QtCommon::SetupHID();
    controller_dialog->refreshConfiguration();

    UpdateWindowTitle();
    SetUpFritchiiUi();

    show();
    ShowWhatsNew();

#ifdef ENABLE_UPDATE_CHECKER
    if (UISettings::values.check_for_updates) {
        update_future = QtConcurrent::run([]() { return UpdateChecker::Check(); });
        update_watcher.connect(&update_watcher, &QFutureWatcher<QString>::finished, this,
                               &MainWindow::OnEmulatorUpdateAvailable);
        update_watcher.setFuture(update_future);
    }
#endif

    // Setup content providers.
    QtCommon::SetupContentProviders();

    // Gen keys if necessary
    OnCheckFirmwareDecryption(false);

#ifdef __unix__
    OnCheckGraphicsBackend();
#endif

    // Check for orphaned profiles and reset profile data if necessary
    QtCommon::Content::FixProfiles();

    if (Settings::values.use_dev_keys.GetValue()) {
        Core::Crypto::KeyManager::Instance().ReloadKeys();
    }
    game_list->PopulateAsync(UISettings::values.game_dirs);

    // Set up game list mode checkboxes.
    SetGameListMode(UISettings::values.game_list_mode.GetValue());

    // make sure menubar has the arrow cursor instead of inheriting from this
    ui->menubar->setCursor(QCursor());
    statusBar()->setCursor(QCursor());

    mouse_hide_timer.setInterval(default_mouse_hide_timeout);
    connect(&mouse_hide_timer, &QTimer::timeout, this, &MainWindow::HideMouseCursor);
    connect(ui->menubar, &QMenuBar::hovered, this, &MainWindow::ShowMouseCursor);

    update_input_timer.setInterval(default_input_update_timeout);
    connect(&update_input_timer, &QTimer::timeout, this, &MainWindow::UpdateInputDrivers);
    update_input_timer.start();

    if (has_broken_vulkan) {
        UISettings::values.has_broken_vulkan = true;

        QMessageBox::warning(this, tr("Broken Vulkan Installation Detected"),
                             tr("Vulkan initialization failed during boot."));
#ifdef HAS_OPENGL
        Settings::values.renderer_backend = Settings::RendererBackend::OpenGL_GLSL;
#else
        Settings::values.renderer_backend = Settings::RendererBackend::Null;
#endif

        UpdateAPIText();
        renderer_status_button->setDisabled(true);
        renderer_status_button->setChecked(false);
    } else {
        VkDeviceInfo::PopulateRecords(vk_device_records, this->window()->windowHandle());
    }

    // On macOS, SDL video would pump AppKit events alongside Qt and disrupt native menus.
#if !defined(_WIN32) && !defined(__APPLE__)
    SDL_InitSubSystem(SDL_INIT_VIDEO);

    // Set a screensaver inhibition reason string. Currently passed to DBus by SDL and visible to
    // the user through their desktop environment.
    //: TRANSLATORS: This string is shown to the user to explain why yuzu needs to prevent the
    //: computer from sleeping
    QByteArray wakelock_reason = tr("Running a game").toUtf8();
    SDL_SetHint(SDL_HINT_SCREENSAVER_INHIBIT_ACTIVITY_NAME, wakelock_reason.data());

    // SDL disables the screen saver by default, and setting the hint
    // SDL_HINT_VIDEO_ALLOW_SCREENSAVER doesn't seem to work, so we just enable the screen saver
    // for now.
    SDL_EnableScreenSaver();
#endif

    SetupPrepareForSleep();

    // Some moron added a race condition to the status bar
    // so now we have to make this completely unnecessary call
    // to prevent the UI from blowing up.
    UpdateUITheme();

    if (QStringList args = QApplication::arguments(); args.size() >= 2) {
        QList<QByteArray> qba{};
        for (auto const& e : args)
            qba.push_back(e.toUtf8());
        std::vector<char*> args_cstr{};
        for (auto& e : qba)
            args_cstr.push_back(e.data());

        auto const lp = Core::ParseLaunchParams(*QtCommon::system, args_cstr.size(), args_cstr.data(), nullptr);

        // Override fullscreen setting if gamepath or argument is provided
        if (!lp.filepath.empty() || lp.fullscreen) {
            ui->action_Fullscreen->setChecked(lp.fullscreen);
        }

        if (!lp.filepath.empty()) {
            BootGame(QString::fromStdString(lp.filepath), ApplicationAppletParameters());
        } else if (lp.launch_setup) {
            LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::Starter), std::nullopt);
        } else if (lp.launch_qlaunch) {
            LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::QLaunch), std::nullopt);
        } else if (lp.launch_hlaunch) {
            std::filesystem::path const sd_dir =
                Common::FS::GetEdenPathString(Common::FS::EdenPath::SDMCDir);
            auto const hbl_path = (sd_dir / "atmosphere" / "hbl.nsp").string();
            BootGame(
                QString::fromStdString(hbl_path),
                LibraryAppletParameters(0x010000000000100Dull, Service::AM::AppletId::QLaunch));
        }
    }

    // Once the window is up and no game was started with it; else when that game stops.
    QTimer::singleShot(0, this, &MainWindow::OfferRecommendedSettings);
}

MainWindow::~MainWindow() {
#ifdef _WIN32
    Common::Windows::LeaveTurboPowerMode();
#endif
    if (nup_cancel) {
        nup_cancel->store(true);
    }
    nup_watcher.waitForFinished();
#ifdef __APPLE__
    AllowOSSleep();
#endif

    // will get automatically deleted otherwise
    if (render_window->parent() == nullptr) {
        delete render_window;
    }

#ifdef __unix__
    ::close(sig_interrupt_fds[0]);
    ::close(sig_interrupt_fds[1]);
#endif
}

void MainWindow::AmiiboSettingsShowDialog(const Core::Frontend::CabinetParameters& parameters,
                                          std::shared_ptr<Service::NFC::NfcDevice> nfp_device) {
    cabinet_applet =
        new QtAmiiboSettingsDialog(this, parameters, input_subsystem.get(), nfp_device);
    SCOPE_EXIT {
        cabinet_applet->deleteLater();
        cabinet_applet = nullptr;
    };

    cabinet_applet->setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowStaysOnTopHint |
                                   Qt::WindowTitleHint | Qt::WindowSystemMenuHint);
    cabinet_applet->setWindowModality(Qt::WindowModal);

    if (cabinet_applet->exec() == QDialog::Rejected) {
        emit AmiiboSettingsFinished(false, {});
        return;
    }

    emit AmiiboSettingsFinished(true, cabinet_applet->GetName());
}

void MainWindow::AmiiboSettingsRequestExit() {
    if (cabinet_applet) {
        cabinet_applet->reject();
    }
}

void MainWindow::ControllerSelectorReconfigureControllers(
    const Core::Frontend::ControllerParameters& parameters) {
    controller_applet =
        new QtControllerSelectorDialog(this, parameters, input_subsystem.get(), *QtCommon::system);
    SCOPE_EXIT {
        controller_applet->deleteLater();
        controller_applet = nullptr;
    };

    controller_applet->setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint |
                                      Qt::WindowStaysOnTopHint | Qt::WindowTitleHint |
                                      Qt::WindowSystemMenuHint);
    controller_applet->setWindowModality(Qt::WindowModal);
    bool is_success = controller_applet->exec() != QDialog::Rejected;

    // Don't forget to apply settings.
    QtCommon::system->HIDCore().DisableAllControllerConfiguration();
    QtCommon::system->ApplySettings();
    config->SaveAllValues();

    UpdateStatusButtons();

    emit ControllerSelectorReconfigureFinished(is_success);
}

void MainWindow::ControllerSelectorRequestExit() {
    if (controller_applet) {
        controller_applet->reject();
    }
}

void MainWindow::ProfileSelectorSelectProfile(
    const Core::Frontend::ProfileSelectParameters& parameters) {
    profile_select_applet = new QtProfileSelectionDialog(*QtCommon::system, this, parameters);
    SCOPE_EXIT {
        profile_select_applet->deleteLater();
        profile_select_applet = nullptr;
    };

    profile_select_applet->setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint |
                                          Qt::WindowStaysOnTopHint | Qt::WindowTitleHint |
                                          Qt::WindowSystemMenuHint | Qt::WindowCloseButtonHint);
    profile_select_applet->setWindowModality(Qt::WindowModal);
    if (profile_select_applet->exec() == QDialog::Rejected) {
        emit ProfileSelectorFinishedSelection(std::nullopt);
        return;
    }

    const auto uuid = QtCommon::system->GetProfileManager().GetUser(
        static_cast<std::size_t>(profile_select_applet->GetIndex()));
    if (!uuid.has_value()) {
        emit ProfileSelectorFinishedSelection(std::nullopt);
        return;
    }

    emit ProfileSelectorFinishedSelection(uuid);
}

void MainWindow::ProfileSelectorRequestExit() {
    if (profile_select_applet) {
        profile_select_applet->reject();
    }
}

void MainWindow::SoftwareKeyboardInitialize(
    bool is_inline, Core::Frontend::KeyboardInitializeParameters initialize_parameters) {
    if (software_keyboard) {
        LOG_ERROR(Frontend, "The software keyboard is already initialized!");
        return;
    }

    software_keyboard = new QtSoftwareKeyboardDialog(render_window, *QtCommon::system, is_inline,
                                                     std::move(initialize_parameters));

    if (is_inline) {
        connect(
            software_keyboard, &QtSoftwareKeyboardDialog::SubmitInlineText, this,
            [this](Service::AM::Frontend::SwkbdReplyType reply_type, std::u16string submitted_text,
                   s32 cursor_position) {
                emit SoftwareKeyboardSubmitInlineText(reply_type, submitted_text, cursor_position);
            },
            Qt::QueuedConnection);
    } else {
        connect(
            software_keyboard, &QtSoftwareKeyboardDialog::SubmitNormalText, this,
            [this](Service::AM::Frontend::SwkbdResult result, std::u16string submitted_text,
                   bool confirmed) {
                emit SoftwareKeyboardSubmitNormalText(result, submitted_text, confirmed);
            },
            Qt::QueuedConnection);
    }
}

void MainWindow::SoftwareKeyboardShowNormal() {
    if (!software_keyboard) {
        LOG_ERROR(Frontend, "The software keyboard is not initialized!");
        return;
    }

    const auto& layout = render_window->GetFramebufferLayout();

    const auto x = layout.screen.left;
    const auto y = layout.screen.top;
    const auto w = layout.screen.GetWidth();
    const auto h = layout.screen.GetHeight();
    const auto scale_ratio = devicePixelRatioF();

    software_keyboard->ShowNormalKeyboard(render_window->mapToGlobal(QPoint(x, y) / scale_ratio),
                                          QSize(w, h) / scale_ratio);
}

void MainWindow::SoftwareKeyboardShowTextCheck(
    Service::AM::Frontend::SwkbdTextCheckResult text_check_result,
    std::u16string text_check_message) {
    if (!software_keyboard) {
        LOG_ERROR(Frontend, "The software keyboard is not initialized!");
        return;
    }

    software_keyboard->ShowTextCheckDialog(text_check_result, text_check_message);
}

void MainWindow::SoftwareKeyboardShowInline(
    Core::Frontend::InlineAppearParameters appear_parameters) {
    if (!software_keyboard) {
        LOG_ERROR(Frontend, "The software keyboard is not initialized!");
        return;
    }

    const auto& layout = render_window->GetFramebufferLayout();

    const auto x =
        static_cast<int>(layout.screen.left + (0.5f * layout.screen.GetWidth() *
                                               ((2.0f * appear_parameters.key_top_translate_x) +
                                                (1.0f - appear_parameters.key_top_scale_x))));
    const auto y =
        static_cast<int>(layout.screen.top + (layout.screen.GetHeight() *
                                              ((2.0f * appear_parameters.key_top_translate_y) +
                                               (1.0f - appear_parameters.key_top_scale_y))));
    const auto w = static_cast<int>(layout.screen.GetWidth() * appear_parameters.key_top_scale_x);
    const auto h = static_cast<int>(layout.screen.GetHeight() * appear_parameters.key_top_scale_y);
    const auto scale_ratio = devicePixelRatioF();

    software_keyboard->ShowInlineKeyboard(std::move(appear_parameters),
                                          render_window->mapToGlobal(QPoint(x, y) / scale_ratio),
                                          QSize(w, h) / scale_ratio);
}

void MainWindow::SoftwareKeyboardHideInline() {
    if (!software_keyboard) {
        LOG_ERROR(Frontend, "The software keyboard is not initialized!");
        return;
    }

    software_keyboard->HideInlineKeyboard();
}

void MainWindow::SoftwareKeyboardInlineTextChanged(
    Core::Frontend::InlineTextParameters text_parameters) {
    if (!software_keyboard) {
        LOG_ERROR(Frontend, "The software keyboard is not initialized!");
        return;
    }

    software_keyboard->InlineTextChanged(std::move(text_parameters));
}

void MainWindow::SoftwareKeyboardExit() {
    if (!software_keyboard) {
        return;
    }

    software_keyboard->ExitKeyboard();

    software_keyboard = nullptr;
}

void MainWindow::WebBrowserOpenWebPage(const std::string& main_url,
                                       const std::string& additional_args, bool is_local) {
#ifdef YUZU_USE_QT_WEB_ENGINE

    // Raw input breaks with the web applet, Disable web applets if enabled
    if (Settings::values.disable_web_applet || Settings::values.enable_raw_input) {
        emit WebBrowserClosed(Service::AM::Frontend::WebExitReason::WindowClosed,
                              "http://localhost/");
        return;
    }

    web_applet = new QtNXWebEngineView(this, *QtCommon::system, input_subsystem.get());

    ui->action_Pause->setEnabled(false);
    ui->action_Restart->setEnabled(false);
    ui->action_Stop->setEnabled(false);

    {
        QProgressDialog loading_progress(this);
        loading_progress.setLabelText(tr("Loading Web Applet..."));
        loading_progress.setRange(0, 3);
        loading_progress.setValue(0);

        if (is_local && !Common::FS::Exists(main_url)) {
            loading_progress.show();

            auto future = QtConcurrent::run([this] { emit WebBrowserExtractOfflineRomFS(); });

            while (!future.isFinished()) {
                QCoreApplication::processEvents();

                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }

        loading_progress.setValue(1);

        if (is_local) {
            web_applet->LoadLocalWebPage(main_url, additional_args);
        } else {
            web_applet->LoadExternalWebPage(main_url, additional_args);
        }

        if (render_window->IsLoadingComplete()) {
            render_window->hide();
        }

        const auto& layout = render_window->GetFramebufferLayout();
        const auto scale_ratio = devicePixelRatioF();
        web_applet->resize(layout.screen.GetWidth() / scale_ratio,
                           layout.screen.GetHeight() / scale_ratio);
        web_applet->move(layout.screen.left / scale_ratio,
                         (layout.screen.top / scale_ratio) + menuBar()->height());
        web_applet->setZoomFactor(static_cast<qreal>(layout.screen.GetWidth() / scale_ratio) /
                                  static_cast<qreal>(Layout::ScreenUndocked::Width));

        web_applet->setFocus();
        web_applet->show();

        loading_progress.setValue(2);

        QCoreApplication::processEvents();

        loading_progress.setValue(3);
    }

    bool exit_check = false;

    // TODO (Morph): Remove this
    QAction* exit_action = new QAction(tr("Disable Web Applet"), this);
    connect(exit_action, &QAction::triggered, this, [this] {
        const auto result = QMessageBox::warning(
            this, tr("Disable Web Applet"),
            tr("Disabling the web applet can lead to undefined behavior and should only be used "
               "with Super Mario 3D All-Stars. Are you sure you want to disable the web "
               "applet?\n(This can be re-enabled in the Debug settings.)"),
            QMessageBox::Yes | QMessageBox::No);
        if (result == QMessageBox::Yes) {
            Settings::values.disable_web_applet = true;
            web_applet->SetFinished(true);
        }
    });
    ui->menubar->addAction(exit_action);

    while (!web_applet->IsFinished()) {
        QCoreApplication::processEvents();

        if (!exit_check) {
            web_applet->page()->runJavaScript(
                QStringLiteral("end_applet;"), [&](const QVariant& variant) {
                    exit_check = false;
                    if (variant.toBool()) {
                        web_applet->SetFinished(true);
                        web_applet->SetExitReason(
                            Service::AM::Frontend::WebExitReason::EndButtonPressed);
                    }
                });

            exit_check = true;
        }

        if (web_applet->GetCurrentURL().contains(QStringLiteral("localhost"))) {
            if (!web_applet->IsFinished()) {
                web_applet->SetFinished(true);
                web_applet->SetExitReason(Service::AM::Frontend::WebExitReason::CallbackURL);
            }

            web_applet->SetLastURL(web_applet->GetCurrentURL().toStdString());
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    const auto exit_reason = web_applet->GetExitReason();
    const auto last_url = web_applet->GetLastURL();

    web_applet->hide();

    render_window->setFocus();

    if (render_window->IsLoadingComplete()) {
        render_window->show();
    }

    ui->action_Pause->setEnabled(true);
    ui->action_Restart->setEnabled(true);
    ui->action_Stop->setEnabled(true);

    ui->menubar->removeAction(exit_action);

    QCoreApplication::processEvents();

    emit WebBrowserClosed(exit_reason, last_url);

#else

    // Utilize the same fallback as the default web browser applet.
    emit WebBrowserClosed(Service::AM::Frontend::WebExitReason::WindowClosed, "http://localhost/");

#endif
}

void MainWindow::WebBrowserRequestExit() {
#ifdef YUZU_USE_QT_WEB_ENGINE
    if (web_applet) {
        web_applet->SetExitReason(Service::AM::Frontend::WebExitReason::ExitRequested);
        web_applet->SetFinished(true);
    }
#endif
}

void MainWindow::InitializeWidgets() {
    render_window = new GRenderWindow(this, input_subsystem);
    render_window->hide();

    game_list = new GameList(QtCommon::vfs, QtCommon::provider.get(), *play_time_manager,
                             *QtCommon::system, this);
    ui->horizontalLayout->addWidget(game_list);

    game_list_placeholder = new GameListPlaceholder(this);
    ui->horizontalLayout->addWidget(game_list_placeholder);
    game_list_placeholder->setVisible(false);

    loading_screen = new LoadingScreen(this);
    loading_screen->hide();
    ui->horizontalLayout->addWidget(loading_screen);
    connect(loading_screen, &LoadingScreen::Hidden, this, [&] {
        loading_screen->Clear();
        if (emulation_running) {
            render_window->show();
            render_window->setFocus();
        }
    });

    multiplayer_state = new MultiplayerState(this, game_list->GetModel(), ui->action_Leave_Room,
                                             ui->action_Show_Room, *QtCommon::system);
    multiplayer_state->setVisible(false);

    // Create status bar
    message_label = new QLabel();
    // Configured separately for left alignment
    message_label->setFrameStyle(QFrame::NoFrame);
    message_label->setContentsMargins(4, 0, 4, 0);
    message_label->setAlignment(Qt::AlignLeft);
    statusBar()->addPermanentWidget(message_label, 1);

    bg_precache_label = new QLabel();
    bg_precache_label->setVisible(false);
    bg_precache_label->setFrameStyle(QFrame::NoFrame);
    bg_precache_label->setContentsMargins(6, 0, 2, 0);
    bg_precache_label->setStyleSheet(QStringLiteral("color: #a78bfa; font-weight: 600;"));
    bg_precache_label->setToolTip(
        tr("Preparing remaining shaders in the background on 1 low-priority thread. "
           "Runs slower during gameplay to protect FPS and speeds up in menus or when paused."));
    statusBar()->addPermanentWidget(bg_precache_label);

    const QString bg_btn_style = QStringLiteral(
        "QPushButton { background: transparent; color: #c4b5fd; border: 1px solid #3b3556; "
        "border-radius: 4px; padding: 0 5px; min-height: 18px; font-size: 11px; }"
        "QPushButton:hover { background: #2a2440; color: #ffffff; border-color: #a78bfa; }");
    bg_precache_pause_btn = new QPushButton(QStringLiteral("⏸"));
    bg_precache_pause_btn->setVisible(false);
    bg_precache_pause_btn->setFocusPolicy(Qt::NoFocus);
    bg_precache_pause_btn->setCursor(Qt::PointingHandCursor);
    bg_precache_pause_btn->setStyleSheet(bg_btn_style);
    bg_precache_pause_btn->setToolTip(tr("Pause or resume background shader compilation."));
    connect(bg_precache_pause_btn, &QPushButton::clicked, this, [this] {
        const bool now_paused = !VideoCommon::ShaderWarm::IsBackgroundPrecachePaused();
        VideoCommon::ShaderWarm::SetBackgroundPrecachePaused(now_paused);
        bg_precache_pause_btn->setText(now_paused ? QStringLiteral("▶") : QStringLiteral("⏸"));
    });
    statusBar()->addPermanentWidget(bg_precache_pause_btn);

    shader_building_label = new QLabel();
    shader_building_label->setToolTip(tr("The amount of shaders currently being built"));
    res_scale_label = new QLabel();
    res_scale_label->setToolTip(tr("The current selected resolution scaling multiplier."));
    emu_speed_label = new QLabel();
    emu_speed_label->setToolTip(
        tr("Current emulation speed. Values higher or lower than 100% "
           "indicate emulation is running faster or slower than a Switch."));
    game_fps_label = new QLabel();
    game_fps_label->setToolTip(tr("How many frames per second the game is currently displaying. "
                                  "This will vary from game to game and scene to scene."));
    emu_frametime_label = new QLabel();
    emu_frametime_label->setToolTip(
        tr("Time taken to emulate a Switch frame, not counting framelimiting or v-sync. For "
           "full-speed emulation this should be at most 16.67 ms."));

    for (auto& label : {shader_building_label, res_scale_label, emu_speed_label, game_fps_label,
                        emu_frametime_label}) {
        label->setVisible(false);
        label->setFrameStyle(QFrame::NoFrame);
        label->setContentsMargins(4, 0, 4, 0);
        statusBar()->addPermanentWidget(label);
    }

    firmware_label = new QLabel();
    firmware_label->setObjectName(QStringLiteral("FirmwareLabel"));
    firmware_label->setVisible(false);
    firmware_label->setContentsMargins(4, 0, 4, 0);
    firmware_label->setFocusPolicy(Qt::NoFocus);
    statusBar()->addPermanentWidget(firmware_label);

    statusBar()->addPermanentWidget(multiplayer_state->GetStatusText(), 0);
    statusBar()->addPermanentWidget(multiplayer_state->GetStatusIcon(), 0);

    tas_label = new QLabel();
    tas_label->setObjectName(QStringLiteral("TASlabel"));
    tas_label->setFocusPolicy(Qt::NoFocus);
    statusBar()->insertPermanentWidget(0, tas_label);

    volume_popup = new QWidget(this);
    volume_popup->setWindowFlags(Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint | Qt::Popup);
    volume_popup->setLayout(new QVBoxLayout());
    volume_popup->setMinimumWidth(200);

    volume_slider = new QSlider(Qt::Horizontal);
    volume_slider->setObjectName(QStringLiteral("volume_slider"));
    volume_slider->setMaximum(200);
    volume_slider->setPageStep(5);
    volume_popup->layout()->addWidget(volume_slider);

    volume_button = new VolumeButton();
    volume_button->setObjectName(QStringLiteral("TogglableStatusBarButton"));
    volume_button->setFocusPolicy(Qt::NoFocus);
    volume_button->setCheckable(true);
    UpdateVolumeUI();
    connect(volume_slider, &QSlider::valueChanged, this, [this](int percentage) {
        Settings::values.audio_muted = false;
        const auto volume = static_cast<u8>(percentage);
        Settings::values.volume.SetValue(volume);
        UpdateVolumeUI();
    });
    connect(volume_button, &QPushButton::clicked, this, [&] {
        UpdateVolumeUI();
        volume_popup->setVisible(!volume_popup->isVisible());
        QRect rect = volume_button->geometry();
        QPoint bottomLeft = statusBar()->mapToGlobal(rect.topLeft());
        bottomLeft.setY(bottomLeft.y() - volume_popup->geometry().height());
        volume_popup->setGeometry(QRect(bottomLeft, QSize(rect.width(), rect.height())));
    });
    volume_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(volume_button, &QPushButton::customContextMenuRequested,
            [this](const QPoint& menu_location) {
                QMenu context_menu;
                context_menu.addAction(
                    Settings::values.audio_muted ? tr("Unmute") : tr("Mute"), [this] {
                        Settings::values.audio_muted = !Settings::values.audio_muted;
                        UpdateVolumeUI();
                    });

                context_menu.addAction(tr("Reset Volume"), [this] {
                    Settings::values.volume.SetValue(100);
                    UpdateVolumeUI();
                });

                context_menu.exec(volume_button->mapToGlobal(menu_location));
                volume_button->repaint();
            });
    connect(volume_button, &VolumeButton::VolumeChanged, this, &MainWindow::UpdateVolumeUI);

    statusBar()->insertPermanentWidget(0, volume_button);

    frame_gen_status_button = new QPushButton();
    frame_gen_status_button->setObjectName(QStringLiteral("TogglableStatusBarButton"));
    frame_gen_status_button->setFocusPolicy(Qt::NoFocus);
    frame_gen_status_button->setCheckable(true);
    connect(frame_gen_status_button, &QPushButton::clicked, this, [this] {
        Settings::values.frame_gen.SetValue(!Settings::values.frame_gen.GetValue());
        UpdateFrameGenButton();
    });
    UpdateFrameGenButton();
    frame_gen_status_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(frame_gen_status_button, &QPushButton::customContextMenuRequested,
            [this](const QPoint& menu_location) {
                QMenu context_menu;
                for (auto const& [type, text] : ConfigurationShared::frame_gen_type_texts_map) {
                    context_menu.addAction(text, [this, type] {
                        Settings::values.frame_gen_type.SetValue(type);
                        Settings::values.frame_gen.SetValue(true);
                        UpdateFrameGenButton();
                    });
                }
                context_menu.exec(frame_gen_status_button->mapToGlobal(menu_location));
                frame_gen_status_button->repaint();
            });
    statusBar()->insertPermanentWidget(0, frame_gen_status_button);

    // AMD FSR (the game-specific upscaler): whether it runs, which version and at what sizes.
    upscale_status_button = new QPushButton();
    upscale_status_button->setObjectName(QStringLiteral("TogglableStatusBarButton"));
    upscale_status_button->setFocusPolicy(Qt::NoFocus);
    upscale_status_button->setCheckable(true);
    connect(upscale_status_button, &QPushButton::clicked, this, [this] {
        Settings::values.amd_fsr4.SetValue(!Settings::values.amd_fsr4.GetValue());
        OnSaveConfig();
        UpdateUpscaleButton();
    });
    UpdateUpscaleButton();
    statusBar()->insertPermanentWidget(0, upscale_status_button);

#ifdef HAS_RESHADE
    post_shader_status_button = new QPushButton();
    post_shader_status_button->setObjectName(QStringLiteral("TogglableStatusBarButton"));
    post_shader_status_button->setFocusPolicy(Qt::NoFocus);
    post_shader_status_button->setCheckable(true);
    connect(post_shader_status_button, &QPushButton::clicked, this, [this] {
        const bool enabled = Settings::values.post_shader_enabled.GetValue();
        Settings::values.post_shader_enabled.SetValue(!enabled);
        UpdatePostShaderText();
    });
    UpdatePostShaderText();
    post_shader_status_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(post_shader_status_button, &QPushButton::customContextMenuRequested,
            [this](const QPoint& menu_location) {
                QMenu context_menu;

                for (auto const& preset : VideoCore::GetFxPresetCatalog()) {
                    context_menu.addAction(QString::fromStdString(preset.name),
                                           [this, name = preset.name] {
                                               VideoCore::ApplyFxPreset(name);
                                               Settings::values.post_shader_enabled.SetValue(true);
                                               UpdatePostShaderText();
                                           });
                }

                context_menu.addSeparator();
                context_menu.addAction(tr("Configure Effects..."), this,
                                       &MainWindow::OnPostProcessingShaders);

                context_menu.exec(post_shader_status_button->mapToGlobal(menu_location));
                post_shader_status_button->repaint();
            });
    statusBar()->insertPermanentWidget(0, post_shader_status_button);
#endif

    // setup AA button
    aa_status_button = new QPushButton();
    aa_status_button->setObjectName(QStringLiteral("TogglableStatusBarButton"));
    aa_status_button->setFocusPolicy(Qt::NoFocus);
    connect(aa_status_button, &QPushButton::clicked, [&] {
        auto aa_mode = Settings::values.anti_aliasing.GetValue();
        aa_mode = Settings::AntiAliasing(u32(aa_mode) + 1);
        if (u32(aa_mode) > u32(Settings::EnumMetadata<Settings::AntiAliasing>::GetLast()))
            aa_mode = Settings::EnumMetadata<Settings::AntiAliasing>::GetFirst();
        Settings::values.anti_aliasing.SetValue(aa_mode);
        aa_status_button->setChecked(true);
        UpdateAAText();
    });
    UpdateAAText();
    aa_status_button->setCheckable(true);
    aa_status_button->setChecked(true);
    aa_status_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(aa_status_button, &QPushButton::customContextMenuRequested,
            [this](const QPoint& menu_location) {
                QMenu context_menu;
                for (auto const& aa_text_pair : ConfigurationShared::anti_aliasing_texts_map) {
                    context_menu.addAction(aa_text_pair.second, [this, aa_text_pair] {
                        Settings::values.anti_aliasing.SetValue(aa_text_pair.first);
                        UpdateAAText();
                    });
                }
                context_menu.exec(aa_status_button->mapToGlobal(menu_location));
                aa_status_button->repaint();
            });
    statusBar()->insertPermanentWidget(0, aa_status_button);

    // Setup Filter button
    filter_status_button = new QPushButton();
    filter_status_button->setObjectName(QStringLiteral("TogglableStatusBarButton"));
    filter_status_button->setFocusPolicy(Qt::NoFocus);
    connect(filter_status_button, &QPushButton::clicked, this, &MainWindow::OnToggleAdaptingFilter);
    UpdateFilterText();
    filter_status_button->setCheckable(true);
    filter_status_button->setChecked(true);
    filter_status_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(filter_status_button, &QPushButton::customContextMenuRequested,
            [this](const QPoint& menu_location) {
                QMenu context_menu;
                for (auto const& filter_text_pair : ConfigurationShared::scaling_filter_texts_map) {
                    context_menu.addAction(filter_text_pair.second, [this, filter_text_pair] {
                        Settings::values.scaling_filter.SetValue(filter_text_pair.first);
                        UpdateFilterText();
                    });
                }
                context_menu.exec(filter_status_button->mapToGlobal(menu_location));
                filter_status_button->repaint();
            });
    statusBar()->insertPermanentWidget(0, filter_status_button);

    // Setup Dock button
    dock_status_button = new QPushButton();
    dock_status_button->setObjectName(QStringLiteral("DockingStatusBarButton"));
    dock_status_button->setFocusPolicy(Qt::NoFocus);
    connect(dock_status_button, &QPushButton::clicked, this, &MainWindow::OnToggleDockedMode);
    dock_status_button->setCheckable(true);
    UpdateDockedButton();
    dock_status_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(dock_status_button, &QPushButton::customContextMenuRequested,
            [this](const QPoint& menu_location) {
                QMenu context_menu;

                for (auto const& pair : ConfigurationShared::use_docked_mode_texts_map) {
                    context_menu.addAction(pair.second, [this, &pair] {
                        if (pair.first != Settings::values.use_docked_mode.GetValue()) {
                            OnToggleDockedMode();
                        }
                    });
                }
                context_menu.exec(dock_status_button->mapToGlobal(menu_location));
                dock_status_button->repaint();
            });
    statusBar()->insertPermanentWidget(0, dock_status_button);

#ifdef _WIN32
    power_mode_button = new QPushButton();
    power_mode_button->setObjectName(QStringLiteral("PowerModeStatusBarButton"));
    power_mode_button->setCheckable(true);
    power_mode_button->setFocusPolicy(Qt::NoFocus);
    connect(power_mode_button, &QPushButton::clicked, this,
            &MainWindow::OnToggleWindowsPowerMode);
    power_mode_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(power_mode_button, &QPushButton::customContextMenuRequested, this,
            [this](const QPoint&) { OnWindowsTweaksDialog(); });
    UpdateWindowsPowerButton();
    statusBar()->insertPermanentWidget(0, power_mode_button);
#endif

    // Setup GPU Accuracy button
    gpu_accuracy_button = new QPushButton();
    gpu_accuracy_button->setObjectName(QStringLiteral("GPUStatusBarButton"));
    gpu_accuracy_button->setCheckable(true);
    gpu_accuracy_button->setFocusPolicy(Qt::NoFocus);
    connect(gpu_accuracy_button, &QPushButton::clicked, this, &MainWindow::OnToggleGpuAccuracy);
    UpdateGPUAccuracyButton();
    gpu_accuracy_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(gpu_accuracy_button, &QPushButton::customContextMenuRequested,
            [this](const QPoint& menu_location) {
                QMenu context_menu;

                for (auto const& gpu_accuracy_pair : ConfigurationShared::gpu_accuracy_texts_map) {
                    context_menu.addAction(gpu_accuracy_pair.second, [this, gpu_accuracy_pair] {
                        Settings::values.gpu_accuracy.SetValue(gpu_accuracy_pair.first);
                        UpdateGPUAccuracyButton();
                    });
                }
                context_menu.exec(gpu_accuracy_button->mapToGlobal(menu_location));
                gpu_accuracy_button->repaint();
            });
    statusBar()->insertPermanentWidget(0, gpu_accuracy_button);

    // Setup Renderer API button
    renderer_status_button = new QPushButton();
    renderer_status_button->setObjectName(QStringLiteral("RendererStatusBarButton"));
    renderer_status_button->setCheckable(true);
    renderer_status_button->setFocusPolicy(Qt::NoFocus);
    connect(renderer_status_button, &QPushButton::clicked, this, &MainWindow::OnToggleGraphicsAPI);
    UpdateAPIText();
    renderer_status_button->setCheckable(true);
    renderer_status_button->setChecked(Settings::values.renderer_backend.GetValue() ==
                                       Settings::RendererBackend::Vulkan);
    renderer_status_button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(renderer_status_button, &QPushButton::customContextMenuRequested,
            [this](const QPoint& menu_location) {
                QMenu context_menu;

                for (auto const& renderer_backend_pair :
                     ConfigurationShared::renderer_backend_texts_map) {
                    if (renderer_backend_pair.first == Settings::RendererBackend::Null) {
                        continue;
                    }
                    context_menu.addAction(
                        renderer_backend_pair.second, [this, renderer_backend_pair] {
                            Settings::values.renderer_backend.SetValue(renderer_backend_pair.first);
                            UpdateAPIText();
                        });
                }
                context_menu.exec(renderer_status_button->mapToGlobal(menu_location));
                renderer_status_button->repaint();
            });
    statusBar()->insertPermanentWidget(0, renderer_status_button);

    // Setup Refresh Button
    refresh_button = new QPushButton();
    refresh_button->setIcon(QIcon::fromTheme(QStringLiteral("view-refresh")));
    refresh_button->setObjectName(QStringLiteral("RefreshButton"));
    refresh_button->setFocusPolicy(Qt::NoFocus);
    connect(refresh_button, &QPushButton::clicked, this, &MainWindow::OnGameListRefresh);

    statusBar()->insertPermanentWidget(0, refresh_button);

    // The six graphics buttons took a third of the bar, and in a 1300 pixel window every button
    // was cut off ("ULKAN", "AST", "ILINEAR"). They live on in a hidden holder, so the code that
    // updates them is unchanged, and one GRAPHICS button opens the same choices as a menu.
    {
        auto* const holder = new QWidget(this);
        legacy_status_holder = holder;
        holder->setObjectName(QStringLiteral("LegacyStatusButtons"));
        holder->hide();
        for (QPushButton* const button : {
                 renderer_status_button, gpu_accuracy_button, dock_status_button,
                 filter_status_button, aa_status_button,
#ifdef HAS_RESHADE
                 post_shader_status_button,
#endif
             }) {
            if (button != nullptr) {
                statusBar()->removeWidget(button);
                button->setParent(holder);
            }
        }
        graphics_menu_button = new QPushButton(tr("GRAPHICS"));
        graphics_menu_button->setObjectName(QStringLiteral("TogglableStatusBarButton"));
        graphics_menu_button->setFocusPolicy(Qt::NoFocus);
        graphics_menu_button->setCheckable(true);
        graphics_menu_button->setChecked(true);
        graphics_menu_button->setToolTip(
            tr("Upscaling filter, anti-aliasing, frame generation, docked or handheld, GPU "
               "accuracy and the graphics settings."));
        connect(graphics_menu_button, &QPushButton::clicked, this, [this] {
            graphics_menu_button->setChecked(true);
            QMenu menu;
            QMenu* const accuracy = menu.addMenu(tr("GPU Accuracy"));
            auto* const levels = new QActionGroup(accuracy);
            for (const auto& [choice, text] : ConfigurationShared::gpu_accuracy_texts_map) {
                QAction* const action = accuracy->addAction(text, [this, level = choice] {
                    Settings::values.gpu_accuracy.SetValue(level);
                    UpdateGPUAccuracyButton();
                });
                action->setCheckable(true);
                action->setChecked(Settings::values.gpu_accuracy.GetValue() == choice);
                levels->addAction(action);
            }
            AddQuickGraphicsMenu(menu);
            // Above the button, as the bar is at the bottom of the window.
            const QSize size = menu.sizeHint();
            menu.exec(graphics_menu_button->mapToGlobal(QPoint{0, -size.height()}));
        });
        statusBar()->insertPermanentWidget(1, graphics_menu_button);

        // DETAILS: the six buttons back on the bar, as in build 11, and the FSR sizes.
        status_details_button = new QPushButton(tr("DETAILS"));
        status_details_button->setObjectName(QStringLiteral("TogglableStatusBarButton"));
        status_details_button->setFocusPolicy(Qt::NoFocus);
        status_details_button->setCheckable(true);
        status_details_button->setToolTip(
            tr("Show the renderer, GPU accuracy, docked or handheld, filter, anti-aliasing and "
               "the FSR render and output sizes on this bar, as in build 11."));
        connect(status_details_button, &QPushButton::toggled, this,
                [this](bool shown) { SetStatusDetails(shown); });
        statusBar()->insertPermanentWidget(2, status_details_button);
        for (QPushButton* const button : {graphics_menu_button, status_details_button}) {
            button->ensurePolished();
            button->setMinimumWidth(button->sizeHint().width());
        }
        if (UISettings::values.show_status_details.GetValue()) {
            status_details_button->setChecked(true);
        }
    }

    statusBar()->setVisible(true);
    setStyleSheet(QStringLiteral("QStatusBar::item{border: none;}"));
}

void MainWindow::InitializeDebugWidgets() {
    QMenu* debug_menu = ui->menu_View_Debugging;

    controller_dialog = new ControllerDialog(QtCommon::system->HIDCore(), input_subsystem, this);
    controller_dialog->hide();
    debug_menu->addAction(controller_dialog->toggleViewAction());
}

void MainWindow::InitializeRecentFileMenuActions() {
    for (int i = 0; i < max_recent_files_item; ++i) {
        actions_recent_files[i] = new QAction(this);
        actions_recent_files[i]->setVisible(false);
        connect(actions_recent_files[i], &QAction::triggered, this, &MainWindow::OnMenuRecentFile);

        ui->menu_recent_files->addAction(actions_recent_files[i]);
    }
    ui->menu_recent_files->addSeparator();
    QAction* action_clear_recent_files = new QAction(this);
    action_clear_recent_files->setText(tr("&Clear Recent Files"));
    connect(action_clear_recent_files, &QAction::triggered, this, [this] {
        UISettings::values.recent_files.clear();
        UpdateRecentFiles();
    });
    ui->menu_recent_files->addAction(action_clear_recent_files);

    UpdateRecentFiles();
}

void MainWindow::LinkActionShortcut(QAction* action, const QString& action_name,
                                    const bool tas_allowed) {
    static const auto main_window = std::string("Main Window");
    action->setShortcut(hotkey_registry.GetKeySequence(main_window, action_name.toStdString()));
    action->setShortcutContext(
        hotkey_registry.GetShortcutContext(main_window, action_name.toStdString()));
    action->setAutoRepeat(false);

    this->addAction(action);

    auto* controller =
        QtCommon::system->HIDCore().GetEmulatedController(Core::HID::NpadIdType::Player1);
    const auto* controller_hotkey =
        hotkey_registry.GetControllerHotkey(main_window, action_name.toStdString(), controller);
    connect(
        controller_hotkey, &ControllerShortcut::Activated, this,
        [action, tas_allowed, this] {
            auto [tas_status, current_tas_frame, total_tas_frames] =
                input_subsystem->GetTas()->GetStatus();
            if (tas_allowed || tas_status == InputCommon::TasInput::TasState::Stopped) {
                action->trigger();
            }
        },
        Qt::QueuedConnection);
}

void MainWindow::InitializeHotkeys() {
    hotkey_registry.LoadHotkeys();

    LinkActionShortcut(ui->action_Load_File, QStringLiteral("Load File"));
    LinkActionShortcut(ui->action_Exit, QStringLiteral("Exit Eglantine"));
    LinkActionShortcut(ui->action_Restart, QStringLiteral("Restart Emulation"));
    LinkActionShortcut(ui->action_Pause, QStringLiteral("Continue/Pause Emulation"));
    LinkActionShortcut(ui->action_Stop, QStringLiteral("Stop Emulation"));
    LinkActionShortcut(ui->action_Show_Filter_Bar, QStringLiteral("Toggle Filter Bar"));
    LinkActionShortcut(ui->action_Show_Status_Bar, QStringLiteral("Toggle Status Bar"));
    LinkActionShortcut(ui->action_Show_Performance_Overlay,
                       QStringLiteral("Toggle Performance Overlay"));
    LinkActionShortcut(ui->action_Fullscreen, QStringLiteral("Fullscreen"));
    LinkActionShortcut(ui->action_Capture_Screenshot, QStringLiteral("Capture Screenshot"));
    if (action_capture_glitch == nullptr) {
        action_capture_glitch = new QAction(tr("Capture Glitch"), this);
        action_capture_glitch->setToolTip(
            tr("Saves what is on screen right now, for finding graphics glitches"));
        connect(action_capture_glitch, &QAction::triggered, this, &MainWindow::OnCaptureGlitch);
    }
    LinkActionShortcut(action_capture_glitch, QStringLiteral("Capture Glitch"));
    LinkActionShortcut(ui->action_TAS_Start, QStringLiteral("TAS Start/Stop"), true);
    LinkActionShortcut(ui->action_TAS_Record, QStringLiteral("TAS Record"), true);
    LinkActionShortcut(ui->action_TAS_Reset, QStringLiteral("TAS Reset"), true);
    LinkActionShortcut(ui->action_View_Lobby, QStringLiteral("Browse Public Game Lobby"));
    LinkActionShortcut(ui->action_Start_Room, QStringLiteral("Create Room"));
    LinkActionShortcut(ui->action_Connect_To_Room, QStringLiteral("Direct Connect to Room"));
    LinkActionShortcut(ui->action_Show_Room, QStringLiteral("Show Current Room"));
    LinkActionShortcut(ui->action_Leave_Room, QStringLiteral("Leave Room"));
    LinkActionShortcut(ui->action_Configure, QStringLiteral("Configure"));
    LinkActionShortcut(ui->action_Configure_Current_Game, QStringLiteral("Configure Current Game"));

    static const QString main_window = QStringLiteral("Main Window");
    const auto connect_shortcut = [&]<typename Fn>(const QString& action_name, const Fn& function) {
        const auto* hotkey =
            hotkey_registry.GetHotkey(main_window.toStdString(), action_name.toStdString(), this);
        auto* controller =
            QtCommon::system->HIDCore().GetEmulatedController(Core::HID::NpadIdType::Player1);
        const auto* controller_hotkey = hotkey_registry.GetControllerHotkey(
            main_window.toStdString(), action_name.toStdString(), controller);
        connect(hotkey, &QShortcut::activated, this, function);
        connect(controller_hotkey, &ControllerShortcut::Activated, this, function,
                Qt::QueuedConnection);
    };

    connect_shortcut(QStringLiteral("Exit Fullscreen"), [&] {
        if (emulation_running && ui->action_Fullscreen->isChecked()) {
            ui->action_Fullscreen->setChecked(false);
            ToggleFullscreen();
        }
    });
    connect_shortcut(QStringLiteral("Change Adapting Filter"), &MainWindow::OnToggleAdaptingFilter);
    connect_shortcut(QStringLiteral("Change Docked Mode"), &MainWindow::OnToggleDockedMode);
    connect_shortcut(QStringLiteral("Change GPU Mode"), &MainWindow::OnToggleGpuAccuracy);
    connect_shortcut(QStringLiteral("Audio Mute/Unmute"), &MainWindow::OnMute);
    connect_shortcut(QStringLiteral("Audio Volume Down"), &MainWindow::OnDecreaseVolume);
    connect_shortcut(QStringLiteral("Audio Volume Up"), &MainWindow::OnIncreaseVolume);

    connect_shortcut(QStringLiteral("Toggle Framerate Limit"), [this] {
        Settings::ToggleStandardMode();
        SetFPSSuffix();
    });

    connect_shortcut(QStringLiteral("Toggle Turbo Speed"), [this] {
        Settings::ToggleTurboMode();
        SetFPSSuffix();
    });

    connect_shortcut(QStringLiteral("Toggle Slow Speed"), [this] {
        Settings::ToggleSlowMode();
        SetFPSSuffix();
    });

    connect_shortcut(QStringLiteral("Toggle Renderdoc Capture"), [] {
        if (Settings::values.enable_renderdoc_hotkey) {
            QtCommon::system->GetRenderdocAPI().ToggleCapture();
        }
    });
    connect_shortcut(QStringLiteral("Toggle Mouse Panning"), [&] {
        Settings::values.mouse_panning = !Settings::values.mouse_panning;
        if (Settings::values.mouse_panning) {
            render_window->installEventFilter(render_window);
            render_window->setAttribute(Qt::WA_Hover, true);
        }
    });
}

void MainWindow::SetDefaultUIGeometry() {
    const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();

    const int w = std::max(1120, avail.width() * 3 / 4);
    const int h = std::max(700, avail.height() * 4 / 5);
    const int x = avail.x() + (avail.width() - w) / 2;
    const int y = avail.y() + (avail.height() - h) / 2;

    setGeometry(x, y, w, h);
}

void MainWindow::RestoreUIState() {
    setWindowFlags(windowFlags() & ~Qt::FramelessWindowHint);
    restoreGeometry(UISettings::values.geometry);
    // Work-around because the games list isn't supposed to be full screen
    if (isFullScreen()) {
        showNormal();
    }
    restoreState(UISettings::values.state);
    render_window->setWindowFlags(render_window->windowFlags() & ~Qt::FramelessWindowHint);
    render_window->restoreGeometry(UISettings::values.renderwindow_geometry);

    game_list->LoadInterfaceLayout();

    ui->action_Single_Window_Mode->setChecked(UISettings::values.single_window_mode.GetValue());
    ToggleWindowMode();

    ui->action_Fullscreen->setChecked(UISettings::values.fullscreen.GetValue());

    ui->action_Enable_Overlay_Applet->setChecked(Settings::values.enable_overlay.GetValue());

    ui->action_Show_Filter_Bar->setChecked(UISettings::values.show_filter_bar.GetValue());
    game_list->SetFilterVisible(ui->action_Show_Filter_Bar->isChecked());

    ui->action_Show_Status_Bar->setChecked(UISettings::values.show_status_bar.GetValue());
    statusBar()->setVisible(ui->action_Show_Status_Bar->isChecked());

    ui->action_Show_Performance_Overlay->setChecked(
        UISettings::values.show_perf_overlay.GetValue());
    if (perf_overlay)
        perf_overlay->setVisible(ui->action_Show_Performance_Overlay->isChecked());
    Debugger::ToggleConsole();
}

void MainWindow::OnAppFocusStateChanged(Qt::ApplicationState state) {
    if (state != Qt::ApplicationHidden && state != Qt::ApplicationInactive &&
        state != Qt::ApplicationActive) {
        LOG_DEBUG(Frontend, "ApplicationState unusual flag: {} ", state);
    }
    if (!emulation_running) {
        return;
    }
    if (UISettings::values.pause_when_in_background) {
        if (QtCommon::emu_thread->IsRunning() &&
            (state & (Qt::ApplicationHidden | Qt::ApplicationInactive))) {
            auto_paused = true;
            OnPauseGame();
        } else if (!QtCommon::emu_thread->IsRunning() && auto_paused &&
                   (state & Qt::ApplicationActive)) {
            auto_paused = false;
            OnStartGame();
        }
    }
    if (UISettings::values.mute_when_in_background) {
        if (!Settings::values.audio_muted &&
            (state & (Qt::ApplicationHidden | Qt::ApplicationInactive))) {
            Settings::values.audio_muted = true;
            auto_muted = true;
        } else if (auto_muted && (state & Qt::ApplicationActive)) {
            Settings::values.audio_muted = false;
            auto_muted = false;
        }
        UpdateVolumeUI();
    }
}

void MainWindow::ConnectWidgetEvents() {
    connect(game_list, &GameList::ReportCompatibilityRequested, this, [this](u64 program_id) {
        if (!report_session || report_session->program_id != program_id || emulation_running ||
            boot_in_progress || close_pending) {
            return;
        }
        CompatibilityReporting::Dialog dialog(*report_session, this);
        dialog.exec();
    });
    connect(game_list, &GameList::BootGame, this, &MainWindow::BootGameFromList);
    connect(game_list, &GameList::GameChosen, this, &MainWindow::OnGameListLoadFile);
    connect(game_list, &GameList::OpenDirectory, this, &MainWindow::OnGameListOpenDirectory);
    connect(game_list, &GameList::OpenFolderRequested, this, &MainWindow::OnGameListOpenFolder);
    connect(game_list, &GameList::OpenTransferableShaderCacheRequested, this,
            [this](u64 program_id) { QtCommon::Path::OpenShaderCache(program_id, this); });
    connect(game_list, &GameList::RemoveInstalledEntryRequested, this,
            &MainWindow::OnGameListRemoveInstalledEntry);
    connect(game_list, &GameList::RemoveFileRequested, this, &MainWindow::OnGameListRemoveFile);
    connect(game_list, &GameList::RemovePlayTimeRequested, this,
            &MainWindow::OnGameListRemovePlayTimeData);
    connect(game_list, &GameList::SetPlayTimeRequested, this, &MainWindow::OnGameListSetPlayTime);
    connect(game_list, &GameList::DumpRomFSRequested, this, &MainWindow::OnGameListDumpRomFS);
    connect(game_list, &GameList::VerifyIntegrityRequested, this,
            &MainWindow::OnGameListVerifyIntegrity);
    connect(game_list, &GameList::ConvertToNupRequested, this,
            &MainWindow::OnGameListConvertToNup);
    connect(game_list, &GameList::PrepareShaderWarmRequested, this,
            &MainWindow::OnGameListPrepareShaderWarm);
    connect(game_list, &GameList::DeleteShaderWarmRequested, this,
            &MainWindow::OnGameListDeleteShaderWarm);
    connect(game_list, &GameList::ExtractNupRequested, this, &MainWindow::OnGameListExtractNup);
    connect(game_list, &GameList::EditNupMetadataRequested, this,
            &MainWindow::OnGameListEditNupMetadata);
#ifdef LICHII_NX_TOOLS
    nx_tools = new NxTools(QtCommon::vfs, this);
    connect(nx_tools, &NxTools::RunningChanged, game_list, &GameList::SetNxToolRunning);
    connect(nx_tools, &NxTools::ArchivesChanged, this, &MainWindow::OnGameListRefresh);
    connect(nx_tools, &NxTools::MetadataWriteFinished, this, [this] {
        nx_metadata_write_in_progress = false;
        if (!close_pending) {
            QtCommon::Game::ResetMetadata(false);
            game_list->SetScanEnabled(true);
            game_list->PopulateAsync(UISettings::values.game_dirs);
        }
    });
    connect(game_list, &GameList::ConvertToNxRequested, this,
            [this](const std::string& path) { OnGameListNxTool(path, &NxTools::ConvertToNx); });
    connect(game_list, &GameList::AddToNxRequested, this,
            [this](const std::string& path) { OnGameListNxTool(path, &NxTools::AddToNx); });
    connect(game_list, &GameList::RemoveFromNxRequested, this,
            [this](const std::string& path) { OnGameListNxTool(path, &NxTools::RemoveFromNx); });
    connect(game_list, &GameList::EditNxMetadataRequested, this,
            &MainWindow::OnGameListEditNxMetadata);
#endif
    connect(game_list, &GameList::CopyTIDRequested, this, &MainWindow::OnGameListCopyTID);
    connect(game_list, &GameList::CreateShortcut, this, &MainWindow::OnGameListCreateShortcut);
    connect(game_list, &GameList::AddDirectory, this, &MainWindow::OnGameListAddDirectory);
    connect(game_list_placeholder, &GameListPlaceholder::AddDirectory, this,
            &MainWindow::OnGameListAddDirectory);
    connect(game_list, &GameList::ShowList, this, &MainWindow::OnGameListShowList);
    connect(game_list, &GameList::PopulatingCompleted,
            [this] { multiplayer_state->UpdateGameList(game_list->GetModel()); });
    connect(game_list, &GameList::SaveConfig, this, &MainWindow::OnSaveConfig);

    connect(game_list, &GameList::OpenPerGameGeneralRequested, this,
            &MainWindow::OnGameListOpenPerGameProperties);
    connect(game_list, &GameList::LinkToRyujinxRequested, this, &MainWindow::OnLinkToRyujinx);

    connect(this, &MainWindow::UpdateInstallProgress, this, &MainWindow::IncrementInstallProgress);

    // Software Keyboard Applet
    connect(this, &MainWindow::EmulationStarting, this, &MainWindow::SoftwareKeyboardExit);
    connect(this, &MainWindow::EmulationStopping, this, &MainWindow::SoftwareKeyboardExit);

    connect(&status_bar_update_timer, &QTimer::timeout, this, &MainWindow::UpdateStatusBar);

    connect(this, &MainWindow::UpdateThemedIcons, multiplayer_state,
            &MultiplayerState::UpdateThemedIcons);
}

void MainWindow::SetupCustomizeMenu() {
    // In the menu bar before Help; rebuilt each time it opens, so the ticks are current.
    auto* const menu = new QMenu(tr("&Customize"), this);
    menuBar()->insertMenu(ui->menu_Help->menuAction(), menu);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] { FillCustomizeMenu(menu); });
}

void MainWindow::ApplyCustomization() {
    UpdateUITheme();
    // The parts CheezyEmu draws itself redraw with the new colours (CheezyTheme::Generation).
    for (QWidget* const widget : QApplication::topLevelWidgets()) {
        widget->update();
    }
    if (game_list != nullptr) {
        for (QWidget* const child : game_list->findChildren<QWidget*>()) {
            child->update();
        }
    }
}

void MainWindow::FillCustomizeMenu(QMenu* menu) {
    menu->clear();
    const auto swatch = [](const QColor& color) {
        QPixmap pixmap(16, 16);
        pixmap.fill(Qt::transparent);
        QPainter painter{&pixmap};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(255, 255, 255, 90), 1));
        painter.setBrush(color);
        painter.drawEllipse(QRectF(1.5, 1.5, 13, 13));
        return QIcon{pixmap};
    };

    // Theme: CheezyEmu's, or the classic ones (build 11's default was Dark Colorful).
    QMenu* const theme_menu = menu->addMenu(tr("Theme"));
    auto* const themes = new QActionGroup(theme_menu);
    struct ThemeChoice {
        QString name;
        const char* key;
    };
    for (const ThemeChoice& choice : {
             ThemeChoice{tr("FritCheeLii"), "cheezy"},
             ThemeChoice{tr("Classic (Dark Colorful, the old look)"), "colorful_dark"},
             ThemeChoice{tr("Classic Midnight Blue"), "colorful_midnight_blue"},
             ThemeChoice{tr("System (follows your desktop)"), "default"},
         }) {
        QAction* const action = theme_menu->addAction(choice.name, [this, key = choice.key] {
            UISettings::values.theme = key;
            ApplyCustomization();
        });
        action->setCheckable(true);
        action->setChecked(UISettings::values.theme == choice.key);
        themes->addAction(action);
    }
    const bool cheezy = UISettings::values.theme == "cheezy";
    menu->addSeparator();

    // A colour: presets, and Custom... (a colour wheel).
    struct Swatch {
        QString name;
        QColor color;
    };
    const auto colour_menu = [&](const QString& title, Setting<std::string>& setting,
                                 const QColor& theme_default, const std::vector<Swatch>& presets) {
        QMenu* const sub = menu->addMenu(title);
        sub->setEnabled(cheezy);
        if (!cheezy) {
            sub->setToolTip(tr("For the FritCheeLii theme"));
        }
        const QColor current = setting.GetValue().empty()
                                   ? theme_default
                                   : QColor(QString::fromStdString(setting.GetValue()));
        auto* const group = new QActionGroup(sub);
        bool matched = false;
        for (const Swatch& preset : presets) {
            QAction* const action =
                sub->addAction(swatch(preset.color), preset.name, [this, &setting, preset, theme_default] {
                    setting = preset.color == theme_default
                                  ? std::string{}
                                  : preset.color.name(QColor::HexRgb).toStdString();
                    ApplyCustomization();
                });
            action->setCheckable(true);
            const bool is_current = preset.color == current;
            matched = matched || is_current;
            action->setChecked(is_current);
            group->addAction(action);
        }
        sub->addSeparator();
        QAction* const custom = sub->addAction(
            swatch(matched ? QColor(Qt::transparent) : current), tr("Custom..."),
            [this, &setting, current, title] {
                const QColor chosen = QColorDialog::getColor(current, this, title);
                if (chosen.isValid()) {
                    setting = chosen.name(QColor::HexRgb).toStdString();
                    ApplyCustomization();
                }
            });
        custom->setCheckable(true);
        custom->setChecked(!matched);
        group->addAction(custom);
    };
    colour_menu(tr("Accent Colour"), UISettings::values.theme_accent, CheezyTheme::DefaultAccent,
                {
                    {tr("Cheese (default)"), CheezyTheme::DefaultAccent},
                    {tr("Tangerine"), QColor(0xFF, 0x8A, 0x3D)},
                    {tr("Strawberry"), QColor(0xFF, 0x4F, 0x6D)},
                    {tr("Bubblegum"), QColor(0xFF, 0x6F, 0xCF)},
                    {tr("Grape"), QColor(0xA9, 0x7C, 0xFF)},
                    {tr("Ocean"), QColor(0x3D, 0xA5, 0xFF)},
                    {tr("Mint"), QColor(0x3D, 0xE8, 0xB0)},
                    {tr("Lime"), QColor(0x9B, 0xE8, 0x3D)},
                    {tr("Snow"), QColor(0xE8, 0xE8, 0xE8)},
                });
    colour_menu(tr("Background Colour"), UISettings::values.theme_background,
                CheezyTheme::DefaultBackground,
                {
                    {tr("Warm Charcoal (default)"), CheezyTheme::DefaultBackground},
                    {tr("Cool Slate"), QColor(0x1B, 0x20, 0x26)},
                    {tr("Deep Blue"), QColor(0x12, 0x1A, 0x2A)},
                    {tr("Forest"), QColor(0x14, 0x20, 0x1A)},
                    {tr("Plum"), QColor(0x22, 0x14, 0x2A)},
                    {tr("Midnight Black"), QColor(0x16, 0x16, 0x16)},
                });

    // Button shape.
    QMenu* const shape_menu = menu->addMenu(tr("Button Shape"));
    shape_menu->setEnabled(cheezy);
    auto* const shapes = new QActionGroup(shape_menu);
    const u32 current_shape = UISettings::values.theme_shape.GetValue();
    for (const auto& [value, name] : std::initializer_list<std::pair<u32, QString>>{
             {0, tr("Rounded Pills (default)")}, {1, tr("Soft Corners")}, {2, tr("Square")}}) {
        QAction* const action = shape_menu->addAction(name, [this, shape = value] {
            UISettings::values.theme_shape = shape;
            ApplyCustomization();
        });
        action->setCheckable(true);
        action->setChecked(current_shape == value);
        shapes->addAction(action);
    }

    menu->addSeparator();
    menu->addAction(tr("Reset to Defaults"), [this] {
        UISettings::values.theme = "cheezy";
        UISettings::values.theme_accent = std::string{};
        UISettings::values.theme_background = std::string{};
        UISettings::values.theme_shape = 0;
        ApplyCustomization();
    });
}

void MainWindow::ConnectMenuEvents() {
    SetupCustomizeMenu();
    const auto connect_menu = [&]<typename Fn>(QAction* action, const Fn& event_fn) {
        connect(action, &QAction::triggered, this, event_fn);
        // Add actions to this window so that hiding menus in fullscreen won't disable them
        addAction(action);
        // Add actions to the render window so that they work outside of single window mode
        render_window->addAction(action);
    };

    // File
    connect_menu(ui->action_Load_File, &MainWindow::OnMenuLoadFile);
    connect_menu(ui->action_Load_Folder, &MainWindow::OnMenuLoadFolder);
    connect_menu(ui->action_Install_File_NAND, &MainWindow::OnMenuInstallToNAND);
    {
        // Adding a game folder from any game list view (the home view has no list row for it).
        auto* const add_folder = new QAction(tr("Add Game Folder..."), this);
        ui->menu_File->insertAction(ui->menu_File->actions().value(0), add_folder);
        connect(add_folder, &QAction::triggered, this, &MainWindow::OnGameListAddDirectory);
    }
    connect_menu(ui->action_Exit, &QMainWindow::close);
    connect_menu(ui->action_Load_Amiibo, &MainWindow::OnLoadAmiibo);

    // Emulation
    connect_menu(ui->action_Pause, &MainWindow::OnPauseContinueGame);
    connect_menu(ui->action_Stop, &MainWindow::OnStopGame);
    connect_menu(ui->action_Open_Mods_Page, &MainWindow::OnOpenModsPage);
    connect_menu(ui->action_Open_UserHandbook, &MainWindow::OnOpenUserHandbook);
    connect_menu(ui->action_Restart, &MainWindow::OnRestartGame);
    connect_menu(ui->action_Configure, &MainWindow::OnConfigure);
    connect_menu(ui->action_Configure_Current_Game, &MainWindow::OnConfigurePerGame);

    // View
    connect_menu(ui->action_Fullscreen, &MainWindow::ToggleFullscreen);
    connect_menu(ui->action_Single_Window_Mode, &MainWindow::ToggleWindowMode);
    connect_menu(ui->action_Show_Filter_Bar, &MainWindow::OnToggleFilterBar);
    connect_menu(ui->action_Show_Status_Bar, &MainWindow::OnToggleStatusBar);
    connect_menu(ui->action_Show_Performance_Overlay, &MainWindow::OnTogglePerfOverlay);
#ifdef HAS_RESHADE
    connect_menu(ui->action_Post_Processing_Shaders, &MainWindow::OnPostProcessingShaders);
#else
    ui->action_Post_Processing_Shaders->setVisible(false);
#endif

    connect_menu(ui->action_Reset_Window_Size_720, &MainWindow::ResetWindowSize720);
    connect_menu(ui->action_Reset_Window_Size_900, &MainWindow::ResetWindowSize900);
    connect_menu(ui->action_Reset_Window_Size_1080, &MainWindow::ResetWindowSize1080);
    ui->menu_Reset_Window_Size->addActions({ui->action_Reset_Window_Size_720,
                                            ui->action_Reset_Window_Size_900,
                                            ui->action_Reset_Window_Size_1080});

    connect_menu(ui->action_Grid_View, &MainWindow::SetGridView);
    connect_menu(ui->action_Tree_View, &MainWindow::SetTreeView);
    connect_menu(ui->action_Carousel_View, &MainWindow::SetCarouselView);

    game_size_actions = new QActionGroup(this);
    game_size_actions->setExclusive(true);

    for (size_t i = 0; i < default_game_icon_sizes.size(); i++) {
        const auto current_size = UISettings::values.game_icon_size.GetValue();
        const auto size = default_game_icon_sizes[i].first;
        QAction* action = ui->menuGame_Icon_Size->addAction(GetTranslatedGameIconSize(i));
        action->setCheckable(true);

        if (current_size == size)
            action->setChecked(true);

        game_size_actions->addAction(action);

        connect(action, &QAction::triggered, this, [this, size](bool checked) {
            if (checked) {
                UISettings::values.game_icon_size.SetValue(size);
                CheckIconSize();

                game_list->UpdateIconSizes();
                game_list->RefreshGameDirectory();
            }
        });
    }

    CheckIconSize();

    ui->action_Show_Game_Name->setChecked(UISettings::values.show_game_name.GetValue());
    connect(ui->action_Show_Game_Name, &QAction::triggered, this, &MainWindow::ToggleShowGameName);

    // Multiplayer
    connect(ui->action_View_Lobby, &QAction::triggered, multiplayer_state,
            &MultiplayerState::OnViewLobby);
    connect(ui->action_Start_Room, &QAction::triggered, multiplayer_state,
            &MultiplayerState::OnCreateRoom);
    connect(ui->action_Leave_Room, &QAction::triggered, multiplayer_state,
            &MultiplayerState::OnCloseRoom);
    connect(ui->action_Connect_To_Room, &QAction::triggered, multiplayer_state,
            &MultiplayerState::OnDirectConnectToRoom);
    connect(ui->action_Show_Room, &QAction::triggered, multiplayer_state,
            &MultiplayerState::OnOpenNetworkRoom);
    connect(multiplayer_state, &MultiplayerState::SaveConfig, this, &MainWindow::OnSaveConfig);

    // Tools
    connect_menu(ui->action_Launch_PhotoViewer, [this] {
        LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::PhotoViewer), std::nullopt);
    });
    connect_menu(ui->action_Launch_MiiEdit, [this] {
        LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::MiiEdit), std::nullopt);
    });
    connect_menu(ui->action_Launch_Controller, [this] {
        LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::Controller), std::nullopt);
    });
    connect_menu(ui->action_Launch_QLaunch, [this] {
        LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::QLaunch), std::nullopt);
    });
    // Tools (cabinet)
    connect_menu(ui->action_Launch_Cabinet_Nickname_Owner, [this] {
        LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::Cabinet),
                             {Service::NFP::CabinetMode::StartNicknameAndOwnerSettings});
    });
    connect_menu(ui->action_Launch_Cabinet_Eraser, [this] {
        LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::Cabinet),
                             {Service::NFP::CabinetMode::StartGameDataEraser});
    });
    connect_menu(ui->action_Launch_Cabinet_Restorer, [this] {
        LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::Cabinet),
                             {Service::NFP::CabinetMode::StartRestorer});
    });
    connect_menu(ui->action_Launch_Cabinet_Formatter, [this] {
        LaunchFirmwareApplet(u64(Service::AM::AppletProgramId::Cabinet),
                             {Service::NFP::CabinetMode::StartFormatter});
    });

    connect_menu(ui->action_Desktop, &MainWindow::OnCreateHomeMenuDesktopShortcut);
    connect_menu(ui->action_Application_Menu, &MainWindow::OnCreateHomeMenuApplicationMenuShortcut);
    connect_menu(ui->action_Capture_Screenshot, &MainWindow::OnCaptureScreenshot);

    // TAS
    connect_menu(ui->action_TAS_Start, &MainWindow::OnTasStartStop);
    connect_menu(ui->action_TAS_Record, &MainWindow::OnTasRecord);
    connect_menu(ui->action_TAS_Reset, &MainWindow::OnTasReset);
    connect_menu(ui->action_Configure_Tas, &MainWindow::OnConfigureTas);

    ui->menu_Tools->addSeparator();
    if (action_capture_glitch != nullptr) {
        ui->menu_Tools->addAction(action_capture_glitch);
    }
    // The nx2_switches.txt switches players turn on and off, as checkboxes.
    ui->menu_Tools->addAction(tr("Switch 2 Switches..."), this, [this] {
        Nx2SwitchesDialog dialog(this);
        dialog.exec();
    });
#ifdef _WIN32
    ui->menu_Tools->addAction(tr("Otimizações do Windows..."), this,
                              &MainWindow::OnWindowsTweaksDialog);
#endif

    // Help
    connect_menu(ui->action_Root_Data_Folder, &MainWindow::OnOpenRootDataFolder);
    connect_menu(ui->action_NAND_Folder, &MainWindow::OnOpenNANDFolder);
    connect_menu(ui->action_SDMC_Folder, &MainWindow::OnOpenSDMCFolder);
    connect_menu(ui->action_Mod_Folder, &MainWindow::OnOpenModFolder);
    connect_menu(ui->action_Log_Folder, &MainWindow::OnOpenLogFolder);
    ui->menu_Help->addAction(tr("Export Logs (.zip)..."), this,
                             [this] { FritchiiUi::ExportLogsZip(this); });

    connect_menu(ui->action_Verify_installed_contents, &MainWindow::OnVerifyInstalledContents);
    connect_menu(ui->action_Firmware_From_Folder, &MainWindow::OnInstallFirmware);
    connect_menu(ui->action_Firmware_From_ZIP, &MainWindow::OnInstallFirmwareFromZIP);
    connect_menu(ui->action_Install_Keys, &MainWindow::OnInstallDecryptionKeys);
    connect_menu(ui->action_About, &MainWindow::OnAbout);
    connect_menu(ui->action_Eden_Dependencies, &MainWindow::OnEdenDependencies);
    connect_menu(ui->action_Apply_Recommended_Settings, &MainWindow::OnApplyRecommendedSettings);
    connect_menu(ui->action_Restore_Previous_Settings, &MainWindow::OnRestorePreviousSettings);
    connect(ui->menu_Help, &QMenu::aboutToShow, this, [this] {
        ui->action_Apply_Recommended_Settings->setEnabled(!emulation_running);
        ui->action_Restore_Previous_Settings->setEnabled(!emulation_running);
        ui->action_Restore_Previous_Settings->setVisible(true);
    });
    connect_menu(ui->action_Data_Manager, &MainWindow::OnDataDialog);

#if defined(ENABLE_UPDATE_CHECKER) && (defined(__linux__) || defined(_WIN32))
    auto* restore_action = ui->menu_Help->addAction(tr("Restore Previous Version..."));
    restore_action->setVisible(false);
#ifdef __linux__
    const auto previous_version = [] {
        const std::filesystem::path target{qEnvironmentVariable("APPIMAGE").toStdString()};
        std::error_code ec;
        return !target.empty() && std::filesystem::is_regular_file(
                                      UpdateInstaller::PreviousPath(target), ec)
                   ? target
                   : std::filesystem::path{};
    };
#else
    const auto previous_version = [] {
        const std::filesystem::path backup =
            std::filesystem::path{QCoreApplication::applicationDirPath().toStdWString()} /
            UpdateInstaller::BackupName;
        std::error_code ec;
        return std::filesystem::is_directory(backup, ec) ? backup : std::filesystem::path{};
    };
#endif
    connect(ui->menu_Help, &QMenu::aboutToShow, restore_action,
            [restore_action, previous_version] {
                restore_action->setVisible(!previous_version().empty());
            });
    connect(restore_action, &QAction::triggered, this, [this, previous_version] {
        const auto previous = previous_version();
        if (previous.empty()) {
            return;
        }
        const auto answer = QtCommon::Frontend::Question(
            tr("Restore Previous Version"),
            tr("Go back to the version this one replaced? Your settings and data are not "
               "changed."),
            QtCommon::Frontend::Yes | QtCommon::Frontend::No);
        if (answer != QtCommon::Frontend::Yes) {
            return;
        }
#ifdef __linux__
        const UpdateInstaller::Lock lock{UpdateInstaller::LockPath(previous)};
        std::error_code ec;
        if (!lock.Held()) {
            ec = std::make_error_code(std::errc::device_or_resource_busy);
        }
        if (!lock.Held() || !UpdateInstaller::Rollback(previous, ec)) {
            LOG_ERROR(Frontend, "Could not restore the previous version: {}", ec.message());
            QtCommon::Frontend::Critical(tr("Failed to restore"),
                                         tr("Could not restore the previous version: %1")
                                             .arg(QString::fromStdString(ec.message())));
            return;
        }
        LOG_INFO(Frontend, "Restored the previous version of {}", previous.string());
        UpdateDialog::Restart(this, QString::fromStdString(previous.string()));
#else
        UpdateDialog::LaunchInstaller(this, QString::fromStdWString(previous.wstring()));
#endif
    });
#endif
}

void MainWindow::UpdateMenuState() {
    const bool is_paused = QtCommon::emu_thread == nullptr || !QtCommon::emu_thread->IsRunning();
    const bool is_firmware_available = CheckFirmwarePresence();

    const std::array running_actions{
        ui->action_Stop,
        ui->action_Restart,
        ui->action_Configure_Current_Game,
        ui->action_Load_Amiibo,
        ui->action_Pause,
    };

    const std::array applet_actions{
        ui->action_Launch_PhotoViewer,       ui->action_Launch_Cabinet_Nickname_Owner,
        ui->action_Launch_Cabinet_Eraser,    ui->action_Launch_Cabinet_Restorer,
        ui->action_Launch_Cabinet_Formatter, ui->action_Launch_MiiEdit,
        ui->action_Launch_QLaunch,           ui->action_Launch_Controller};

    for (QAction* action : running_actions) {
        action->setEnabled(emulation_running);
    }

    ui->action_Firmware_From_Folder->setEnabled(!emulation_running);
    ui->action_Firmware_From_ZIP->setEnabled(!emulation_running);
    ui->action_Install_Keys->setEnabled(!emulation_running);

    for (QAction* action : applet_actions) {
        action->setEnabled(is_firmware_available && !emulation_running);
    }

    ui->action_Capture_Screenshot->setEnabled(emulation_running && !is_paused);

    if (emulation_running && is_paused) {
        ui->action_Pause->setText(tr("&Continue"));
    } else {
        ui->action_Pause->setText(tr("&Pause"));
    }

    multiplayer_state->UpdateNotificationStatus();
}

void MainWindow::SetupPrepareForSleep() {
#ifdef __unix__
    if (auto bus = QDBusConnection::systemBus(); bus.isConnected()) {
        // See https://github.com/ConsoleKit2/ConsoleKit2/issues/150
#ifdef __linux__
        const auto dbus_logind_service = QStringLiteral("org.freedesktop.login1");
        const auto dbus_logind_path = QStringLiteral("/org/freedesktop/login1");
        const auto dbus_logind_manager_if = QStringLiteral("org.freedesktop.login1.Manager");
        // const auto dbus_logind_session_if = QStringLiteral("org.freedesktop.login1.Session");
#else
        const auto dbus_logind_service = QStringLiteral("org.freedesktop.ConsoleKit");
        const auto dbus_logind_path = QStringLiteral("/org/freedesktop/ConsoleKit/Manager");
        const auto dbus_logind_manager_if = QStringLiteral("org.freedesktop.ConsoleKit.Manager");
        // const auto dbus_logind_session_if = QStringLiteral("org.freedesktop.ConsoleKit.Session");
#endif
        const bool success = bus.connect(dbus_logind_service, dbus_logind_path,
                                         dbus_logind_manager_if, QStringLiteral("PrepareForSleep"),
                                         QStringLiteral("b"), this, SLOT(OnPrepareForSleep(bool)));
        if (!success)
            LOG_WARNING(Frontend, "Couldn't register PrepareForSleep signal");
    } else {
        LOG_WARNING(Frontend, "QDBusConnection system bus is not connected");
    }
#endif // __unix__
}

void MainWindow::OnPrepareForSleep(bool prepare_sleep) {
    if (QtCommon::emu_thread == nullptr)
        return;

    if (prepare_sleep) {
        if (QtCommon::emu_thread->IsRunning()) {
            auto_paused = true;
            OnPauseGame();
        }
    } else {
        if (!QtCommon::emu_thread->IsRunning() && auto_paused) {
            auto_paused = false;
            OnStartGame();
        }
    }
}

#ifdef __unix__
std::array<int, 3> MainWindow::sig_interrupt_fds{0, 0, 0};

void MainWindow::SetupSigInterrupts() {
    if (sig_interrupt_fds[2] == 1) {
        return;
    }
    socketpair(AF_UNIX, SOCK_STREAM, 0, sig_interrupt_fds.data());
    sig_interrupt_fds[2] = 1;

    struct sigaction sa;
    sa.sa_handler = &MainWindow::HandleSigInterrupt;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESETHAND;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);

    sig_interrupt_notifier = new QSocketNotifier(sig_interrupt_fds[1], QSocketNotifier::Read, this);
    connect(sig_interrupt_notifier, &QSocketNotifier::activated, this,
            &MainWindow::OnSigInterruptNotifierActivated);
    connect(this, &MainWindow::SigInterrupt, this, &MainWindow::close);
}

void MainWindow::HandleSigInterrupt(int sig) {
    if (sig == SIGINT) {
        _exit(1);
    }

    // Calling into Qt directly from a signal handler is not safe,
    // so wake up a QSocketNotifier with this hacky write call instead.
    char a = 1;
    int ret = write(sig_interrupt_fds[0], &a, sizeof(a));
    (void)ret;
}

void MainWindow::OnSigInterruptNotifierActivated() {
    sig_interrupt_notifier->setEnabled(false);

    char a;
    int ret = read(sig_interrupt_fds[1], &a, sizeof(a));
    (void)ret;

    sig_interrupt_notifier->setEnabled(true);

    emit SigInterrupt();
}
#endif // __unix__

void MainWindow::PreventOSSleep() {
#ifdef _WIN32
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);
#elif defined(__APPLE__)
    if (sleep_assertion_id == 0) {
        sleep_assertion_id = MacOS::PreventSleep();
    }
#else
    SDL_DisableScreenSaver();
#endif
}

void MainWindow::AllowOSSleep() {
#ifdef _WIN32
    SetThreadExecutionState(ES_CONTINUOUS);
#elif defined(__APPLE__)
    if (sleep_assertion_id != 0) {
        MacOS::AllowSleep(sleep_assertion_id);
        sleep_assertion_id = 0;
    }
#else
    SDL_EnableScreenSaver();
#endif
}

bool MainWindow::LoadROM(const QString& filename, Service::AM::FrontendAppletParameters params) {
    // Shutdown previous session if the emu thread is still active...
    if (QtCommon::emu_thread != nullptr)
        ShutdownGame();

    if (!render_window->InitRenderTarget())
        return false;

    QtCommon::system->SetFilesystem(QtCommon::vfs);

    if (params.launch_type == Service::AM::LaunchType::FrontendInitiated)
        QtCommon::system->GetUserChannel().clear();

    QtCommon::system->SetFrontendAppletSet({
        std::make_unique<QtAmiiboSettings>(*this), // Amiibo Settings
        (Settings::values.controller_applet_mode.GetValue() == Settings::AppletMode::Disabled)
            ? nullptr
            : std::make_unique<QtControllerSelector>(*this), // Controller Selector
        std::make_unique<QtErrorDisplay>(*this),             // Error Display
        nullptr,                                             // Mii Editor
        nullptr,                                             // Parental Controls
        nullptr,                                             // Photo Viewer
        std::make_unique<QtProfileSelector>(*this),          // Profile Selector
        std::make_unique<QtSoftwareKeyboard>(*this),         // Software Keyboard
        std::make_unique<QtWebBrowser>(*this),               // Web Browser
        nullptr,                                             // Net Connect
    });

    /** firmware check */

    if (!QtCommon::Content::CheckGameFirmware(params.program_id))
        return false;

    /** Exec */
    const Core::SystemResultStatus result{
        QtCommon::system->Load(*render_window, filename.toStdString(), params)};

    if (result != Core::SystemResultStatus::Success) {
        switch (result) {
        case Core::SystemResultStatus::ErrorMemoryAllocation:
            QMessageBox::critical(
                this, tr("Not enough memory to start the game"),
                tr("FritCheeLii could not allocate the game's memory. Close other applications and "
                   "check that your system has enough available memory and paging-file space, "
                   "then try again."));
            break;
        case Core::SystemResultStatus::ErrorGetLoader:
            LOG_CRITICAL(Frontend, "Failed to obtain loader for {}!", filename.toStdString());
            QMessageBox::critical(this, tr("Error while loading ROM!"),
                                  tr("The ROM format is not supported."));
            break;
        case Core::SystemResultStatus::ErrorVideoCore:
            QMessageBox::critical(
                this, tr("An error occurred initializing the video core."),
                tr("This is usually caused by outdated GPU drivers. "
                   "Please see the log for more details. See: "
                   "<a href='https://git.eden-emu.dev/eden-emu/eden/src/branch/master/docs/user/HowToAccessLogs.md'>"
                   "How to access log files</a>."));
            break;
        default:
            if (result > Core::SystemResultStatus::ErrorLoader) {
                const u16 loader_id = static_cast<u16>(Core::SystemResultStatus::ErrorLoader);
                const u16 error_id = static_cast<u16>(result) - loader_id;
                const std::string error_code = fmt::format("({:04X}-{:04X})", loader_id, error_id);
                LOG_CRITICAL(Frontend, "Failed to load ROM! {}", error_code);

                const auto title =
                    tr("Error while loading ROM! %1", "%1 signifies a numeric error code.")
                        .arg(QString::fromStdString(error_code));
                const auto description =
                    tr("%1<br>Please redump your files or ask on Discord/Stoat for help.",
                       "%1 signifies an error string.")
                        .arg(QString::fromStdString(
                            GetResultStatusString(static_cast<Loader::ResultStatus>(error_id))));

                QMessageBox::critical(this, title, description);
            } else {
                QMessageBox::critical(
                    this, tr("Error while loading ROM!"),
                    tr("An unknown error occurred. Please see the log for more details."));
            }
            break;
        }
        return false;
    }
    current_game_path = filename;

    return true;
}

bool MainWindow::SelectAndSetCurrentUser(
    const Core::Frontend::ProfileSelectParameters& parameters) {
    QtProfileSelectionDialog dialog(*QtCommon::system, this, parameters);
    dialog.setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint |
                          Qt::WindowSystemMenuHint | Qt::WindowCloseButtonHint);
    dialog.setWindowModality(Qt::WindowModal);

    if (dialog.exec() == QDialog::Rejected) {
        return false;
    }

    Settings::values.current_user = dialog.GetIndex();
    return true;
}

void MainWindow::BootGame(const QString& filename, Service::AM::FrontendAppletParameters params,
                          StartGameType type) {
#ifdef LICHII_NX_TOOLS
    if (nx_metadata_write_in_progress) {
        QMessageBox::information(this, tr("NX Archive"),
                                 tr("Wait for the NX metadata edit to finish before starting a game."));
        return;
    }
#endif
    if (nup_running && filename.toStdString() == nup_source_path) {
        QMessageBox::information(this, tr("Conversion in Progress"),
                                 tr("This game cannot be started while its dump is being "
                                    "converted."));
        return;
    }
    if (shader_warm_dialog && shader_warm_dialog->IsRunning()) {
        QMessageBox::information(this, tr("Shader Precache in Progress"),
                                 tr("Games cannot be started while the shader precache is being "
                                    "built. Wait for it to finish or cancel it."));
        shader_warm_dialog->raise();
        shader_warm_dialog->activateWindow();
        return;
    }
    if (boot_in_progress || close_pending) {
        return;
    }
    boot_in_progress = true;
    game_list->SetScanEnabled(false);
    QElapsedTimer boot_timer;
    boot_timer.start();
    SCOPE_EXIT {
        boot_in_progress = false;
        LOG_INFO(Frontend, "Launch finished: elapsed_ms={} running={}", boot_timer.elapsed(),
                 emulation_running);
        if (!emulation_running && !close_pending) {
            game_list->SetScanEnabled(true);
            game_list->PopulateAsync(UISettings::values.game_dirs);
        }
        if (close_pending) {
            QTimer::singleShot(0, this, &QWidget::close);
        }
    };
    if (emulation_running) {
        ShutdownGame();
    }
    if (close_pending) {
        return;
    }
    if (needs_restart_after_force_stop && type == StartGameType::Normal && !filename.isEmpty()) {
        LOG_INFO(Frontend,
                 "Restarting FritCheeLii cleanly for next launch after previous ForceStop");
        UpdateUISettings();
        game_list->SaveInterfaceLayout();
        config->SaveAllValues();
        if (QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                    QStringList{QStringLiteral("-g"), filename})) {
            close_pending = true;
            QCoreApplication::quit();
            return;
        }
    }
    LOG_INFO(Frontend, "FritCheeLii starting...");
    report_session.reset();
    game_list->SetReportableProgramId(0);

    if (params.program_id == 0 ||
        params.program_id > static_cast<u64>(Service::AM::AppletProgramId::MaxProgramId)) {
        StoreRecentFile(filename); // Put the filename on top of the list
    }

    // Save configurations
    UpdateUISettings();
    game_list->SaveInterfaceLayout();
    config->SaveAllValues();

    u64 title_id{0};

    last_filename_booted = filename;

    QtCommon::Content::configureFilesystemProvider(filename.toStdString());
    const auto v_file = Core::GetGameFileFromPath(QtCommon::vfs, filename.toUtf8().constData());
    const auto loader =
        Loader::GetLoader(*QtCommon::system, v_file, params.program_id, params.program_index);

    if (loader != nullptr && loader->ReadProgramId(title_id) == Loader::ResultStatus::Success &&
        type == StartGameType::Normal) {
        // Load per game settings
        const auto file_path =
            std::filesystem::path{Common::U16StringFromBuffer(filename.utf16(), filename.size())};
        const auto config_file_name = title_id == 0
                                          ? Common::FS::PathToUTF8String(file_path.filename())
                                          : fmt::format("{:016X}", title_id);
        QtConfig per_game_config(config_file_name, Config::ConfigType::PerGameConfig);
        QtCommon::system->HIDCore().ReloadInputDevices();
        QtCommon::system->ApplySettings();
    }

    if (title_id == 0x0400486024DEC000ULL && type == StartGameType::Normal &&
        !Settings::values.oot_addon_warned.GetValue() &&
        (Settings::values.astc_recompression.GetValue() != Settings::AstcRecompression::Uncompressed ||
         Settings::values.oot_fsr_preset.GetValue() == Settings::OotFsrPreset::Balanced ||
         Settings::values.oot_fsr_preset.GetValue() == Settings::OotFsrPreset::Performance ||
         Settings::values.oot_fsr_preset.GetValue() == Settings::OotFsrPreset::UltraPerformance)) {
        auto& disabled = Settings::values.disabled_addons[title_id];
        const auto has_disabled = [&](const char* name) {
            return std::ranges::any_of(disabled, [&](const std::string& s) {
                return s.find(name) != std::string::npos;
            });
        };
        const bool max_res_on = !has_disabled("Max Resolution");
        const bool tex_pool_on = !has_disabled("Texture Pool x2");
        if (max_res_on || tex_pool_on) {
            Settings::values.oot_addon_warned.SetValue(true);
            QMessageBox box(
                QMessageBox::Warning, tr("Heavy Built-in Add-Ons Active"),
                tr("Max Resolution or Texture Pool x2 is enabled alongside a light/entry graphics "
                   "preset.\n\nOn GPUs in this tier (e.g. GTX 1650 / RX 580 or lower VRAM), these "
                   "two patches can cause VRAM overflow, FPS drops, or unexpected closes.\n\n"
                   "Disable them now for smoother performance?"),
                QMessageBox::NoButton, this);
            QPushButton* const disable_btn =
                box.addButton(tr("Disable (Recommended)"), QMessageBox::AcceptRole);
            box.setDefaultButton(disable_btn);
            box.addButton(tr("Keep Enabled"), QMessageBox::RejectRole);
            box.exec();
            if (box.clickedButton() == disable_btn) {
                if (max_res_on) {
                    disabled.emplace_back("Max Resolution (built-in)");
                }
                if (tex_pool_on) {
                    disabled.emplace_back("Texture Pool x2 (built-in)");
                }
            }
            config->SaveAllValues();
        }
    }

    if (title_id == Settings::MarioKartWorldProgramId && !asked_recommended_mkw_settings) {
        asked_recommended_mkw_settings = true;
        use_recommended_mkw_settings =
            QMessageBox::question(
                this, tr("Recommended Mario Kart World settings"),
                tr("Use the recommended settings for Mario Kart World?\n\n"
                   "Vulkan, 1x resolution, GPU Fast, asynchronous shaders, BC3, conservative VRAM, "
                   "reactive flushing off, FIFO Relaxed VSync, handheld mode, ScaleForce, and "
                   "FXAA.\n\n"
                   "They apply to Mario Kart World until FritCheeLii is closed. Your saved settings "
                   "are not changed."),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
        LOG_INFO(Config, "MKW recommended settings accepted: {}", use_recommended_mkw_settings);
    }
    if (Settings::ApplyMarioKartWorldPreset(Settings::values, title_id,
                                          use_recommended_mkw_settings)) {
        QtCommon::system->ApplySettings();
        Settings::UpdateGPUAccuracy();
        LOG_INFO(Config, "Applied recommended MKW settings after per-game configuration");
    }
    if (Settings::ApplyNonOotCompatibilityPreset(Settings::values, title_id)) {
        QtCommon::system->ApplySettings();
        Settings::UpdateGPUAccuracy();
        LOG_INFO(Config, "Applied automatic balanced compatibility preset for non-OoT title {:016X}",
                 title_id);
    }
    PrepareShaderPrecache(title_id, std::filesystem::path{filename.toStdU16String()});
    Settings::LogSettings();

    if (UISettings::values.select_user_on_boot && !user_flag_cmd_line) {
        const Core::Frontend::ProfileSelectParameters parameters{
            .mode = Service::AM::Frontend::UiMode::UserSelector,
            .invalid_uid_list = {},
            .display_options = {},
            .purpose = Service::AM::Frontend::UserSelectionPurpose::General,
        };
        if (SelectAndSetCurrentUser(parameters) == false) {
            return;
        }
    }

    // If the user specifies -u (successfully) on the cmd line, don't prompt for a user on first
    // game startup only. If the user stops emulation and starts a new one, go back to the expected
    // behavior of asking.
    user_flag_cmd_line = false;

    FileSys::VirtualFile prepared_romfs;
    if (loader && loader->GetFileType() == Loader::FileType::DeconstructedRomDirectory) {
        QProgressDialog progress(tr("Preparing game files..."), QString{}, 0, 0, this);
        progress.setWindowModality(Qt::ApplicationModal);
        progress.setWindowFlag(Qt::WindowCloseButtonHint, false);
        progress.setCancelButton(nullptr);
        progress.setMinimumDuration(0);
        QFutureWatcher<FileSys::VirtualFile> watcher;
        QEventLoop loop;
        connect(&watcher, &QFutureWatcher<FileSys::VirtualFile>::finished, &loop, &QEventLoop::quit);
        watcher.setFuture(QtConcurrent::run([&loader] {
            FileSys::VirtualFile image;
            loader->ReadRomFS(image);
            return image;
        }));
        progress.show();
        loop.exec();
        try {
            prepared_romfs = watcher.result();
        } catch (const std::exception& error) {
            LOG_ERROR(Frontend, "Loose RomFS preparation failed: {}", error.what());
            QMessageBox::critical(this, tr("Unable to prepare game files"),
                                  tr("Game preparation failed. See the log for details."));
            return;
        }
        if (close_pending) {
            return;
        }
    }

    QElapsedTimer load_timer;
    load_timer.start();
    if (!LoadROM(filename, params)) {
        LOG_ERROR(Frontend, "Core load failed: elapsed_ms={}", load_timer.elapsed());
        return;
    }
    LOG_INFO(Frontend, "Core load completed: elapsed_ms={}", load_timer.elapsed());

    const auto report_program_id = QtCommon::system->GetApplicationProcessProgramID();
    if (Settings::CurrentProgramIsSwitch2() && report_program_id != 0) {
        auto& session = report_session.emplace();
        session.program_id = report_program_id;
        const FileSys::PatchManager pm(report_program_id,
                                       QtCommon::system->GetFileSystemController(),
                                       QtCommon::system->GetContentProvider());
        if (const auto metadata = pm.GetControlMetadata(); metadata.first) {
            session.title = QString::fromStdString(metadata.first->GetApplicationName());
            session.game_version = QString::fromStdString(metadata.first->GetVersionString());
        }
        if (session.title.trimmed().isEmpty()) {
            std::string title;
            if (QtCommon::system->GetGameName(title) == Loader::ResultStatus::Success) {
                session.title = QString::fromStdString(title);
            }
        }
        FileSys::VirtualFile update_raw;
        auto& report_loader = QtCommon::system->GetAppLoader();
        report_loader.ReadUpdateRaw(update_raw);
        QList<CompatibilityReporting::Addon> mods;
        QList<CompatibilityReporting::Addon> updates;
        for (const auto& patch : pm.GetPatches(update_raw)) {
            auto* entries = patch.type == FileSys::PatchType::Mod      ? &mods
                            : patch.type == FileSys::PatchType::Update ? &updates
                                                                       : nullptr;
            if (entries) {
                entries->push_back({QString::fromStdString(patch.name),
                                    QString::fromStdString(patch.version), patch.enabled});
            }
        }
        if (report_loader.GetFileType() == Loader::FileType::NUP) {
            std::string version;
            if (report_loader.ReadDisplayVersion(version) == Loader::ResultStatus::Success &&
                !version.empty()) {
                session.game_version = QString::fromStdString(version);
                updates.push_back(
                    {QStringLiteral("Loaded NUP package"), session.game_version, true});
            }
        }
        session.mods = CompatibilityReporting::SummarizeEnabledAddons(mods);
        session.updates = CompatibilityReporting::SummarizeEnabledAddons(updates);
        session.build = QStringLiteral("FritCheeLii %1 (%2)")
                            .arg(QString::fromUtf8(Common::g_build_version),
                                 QString::fromUtf8(Common::g_scm_rev).left(12));
#ifdef ARCHITECTURE_x86_64
        session.cpu = QString::fromLatin1(Common::g_cpu_caps.cpu_string,
                                          sizeof(Common::g_cpu_caps.cpu_string))
                          .section(QChar{}, 0, 0)
                          .trimmed();
#endif
        session.os = QSysInfo::prettyProductName();
        const auto memory = Common::GetMemInfo().TotalPhysicalMemory;
        if (memory != 0) {
            session.ram =
                QStringLiteral("%1 GiB").arg(double(memory) / (1024 * 1024 * 1024), 0, 'f', 1);
        }
        const auto& device_info = QtCommon::system->Renderer().GetDeviceInfo();
        session.gpu = QString::fromStdString(device_info.model);
        session.driver = QString::fromStdString(device_info.driver);
        session.graphics_api = QString::fromStdString(device_info.api);
        session.settings =
            QStringLiteral("Launch settings: %1 mode; resolution scale %2x; "
                           "GPU accuracy %3; asynchronous shaders %4.")
                .arg(Settings::IsDockedMode() ? QStringLiteral("Docked")
                                              : QStringLiteral("Handheld"))
                .arg(Settings::values.resolution_info.up_factor)
                .arg(Settings::values.gpu_accuracy.GetValue() == Settings::GpuAccuracy::High
                         ? QStringLiteral("High")
                         : QStringLiteral("Low"))
                .arg(Settings::values.use_asynchronous_shaders.GetValue() ? QStringLiteral("on")
                                                                          : QStringLiteral("off"));
    }

    QtCommon::system->SetShuttingDown(false);
    game_list->setDisabled(true);

    // Create and start the emulation thread
    QtCommon::emu_thread = std::make_unique<EmuThread>();
    emit EmulationStarting();
    QtCommon::emu_thread->start();

    // Register an ExecuteProgram callback such that Core can execute a sub-program
    QtCommon::system->RegisterExecuteProgramCallback(
        [this](std::size_t program_index_) { render_window->ExecuteProgram(program_index_); });

    QtCommon::system->RegisterExitCallback([this] {
        QtCommon::emu_thread->ForceStop();
        render_window->Exit();
    });

    QtCommon::system->RegisterApplicationChangedCallback([this](u64 changed_program_id) {
        if (QtCommon::emu_thread)
            QtCommon::emu_thread->RequestDiskShaderCacheReload(changed_program_id);

        QMetaObject::invokeMethod(
            this, [this, changed_program_id] { this->OnApplicationChanged(changed_program_id); },
            Qt::QueuedConnection);
    });

    connect(render_window, &GRenderWindow::Closed, this, &MainWindow::OnStopGame);
    connect(render_window, &GRenderWindow::MouseActivity, this, &MainWindow::OnMouseActivity);

    connect(QtCommon::emu_thread.get(), &EmuThread::LoadProgress, loading_screen,
            &LoadingScreen::OnLoadProgress, Qt::QueuedConnection);

    connect(
        QtCommon::emu_thread.get(), &EmuThread::ShaderCacheReloadStarted, this,
        [this] {
            loading_screen->Prepare(QtCommon::system->GetAppLoader());
            loading_screen->show();
            render_window->hide();
        },
        Qt::QueuedConnection);

    connect(
        QtCommon::emu_thread.get(), &EmuThread::ShaderCacheReloadFinished, this,
        [this] {
            loading_screen->OnLoadComplete();
        },
        Qt::QueuedConnection);

    // Update the GUI
    UpdateStatusButtons();
    if (ui->action_Single_Window_Mode->isChecked()) {
        game_list->hide();
        game_list_placeholder->hide();
    }
    status_bar_update_timer.start(500);
    renderer_status_button->setDisabled(true);
    frame_gen_status_button->setDisabled(true);
    upscale_status_button->setDisabled(true);
    upscale_frames = 0;
    upscale_running = false;
    frame_gen_state = VideoCore::FrameGenState::Pending;
    frame_gen_frames = 0;
    frame_gen_generating = false;
    refresh_button->setDisabled(true);
    SetFPSSuffix();

    if (UISettings::values.hide_mouse || Settings::values.mouse_panning) {
        render_window->installEventFilter(render_window);
        render_window->setAttribute(Qt::WA_Hover, true);
    }

    if (UISettings::values.hide_mouse) {
        mouse_hide_timer.start();
    }

    render_window->InitializeCamera();

    std::string title_name;
    std::string title_version;
    const auto res = QtCommon::system->GetGameName(title_name);

    const auto metadata = [title_id] {
        const FileSys::PatchManager pm(title_id, QtCommon::system->GetFileSystemController(),
                                       QtCommon::system->GetContentProvider());
        return pm.GetControlMetadata();
    }();
    if (metadata.first != nullptr) {
        title_version = metadata.first->GetVersionString();
        title_name = metadata.first->GetApplicationName();
    }
    if (res != Loader::ResultStatus::Success || title_name.empty()) {
        title_name = Common::FS::PathToUTF8String(
            std::filesystem::path{Common::U16StringFromBuffer(filename.utf16(), filename.size())}
                .filename());
    }
    const bool is_64bit = QtCommon::system->Kernel().ApplicationProcess()->Is64Bit();
    const auto instruction_set_suffix = is_64bit ? tr("(64-bit)") : tr("(32-bit)");
    title_name = tr("%1 %2", "%1 is the title name. %2 indicates if the title is 64-bit or 32-bit")
                     .arg(QString::fromStdString(title_name), instruction_set_suffix)
                     .toStdString();
    LOG_INFO(Frontend, "Booting game: {:016X} | {} | {}", title_id, title_name, title_version);
    const auto gpu_vendor = QtCommon::system->GPU().Renderer().GetDeviceVendor();
    UpdateWindowTitle(title_name, title_version, gpu_vendor);

    loading_screen->Prepare(QtCommon::system->GetAppLoader());
    loading_screen->show();
    if (game_controls_strip != nullptr) {
        game_controls_strip->Start();
    }
    // The start chime, over the game's music, which plays on through the loading screen (also
    // when the game was started some other way than from the list).
    MenuSounds::Chime();
    MenuSounds::StartGame(filename.toStdString(), title_id);
    // CHEEZYEMU_GLITCH_TEST=<seconds> (test): Capture Glitch that long after the game starts.
    if (const char* const glitch_test = std::getenv("CHEEZYEMU_GLITCH_TEST"); glitch_test != nullptr) {
        QTimer::singleShot(std::max(1, std::atoi(glitch_test)) * 1000, this,
                           &MainWindow::OnCaptureGlitch);
    }

    emulation_running = true;
#ifdef _WIN32
    if (UISettings::values.windows_turbo_power.GetValue()) {
        Common::Windows::EnterTurboPowerMode();
    }
    UpdateWindowsPowerButton();
#endif
    if (ui->action_Fullscreen->isChecked()) {
        ShowFullscreen();
    } else if (!(ui->action_Single_Window_Mode->isChecked() ? isMaximized()
                                                            : render_window->isMaximized())) {
        if (Settings::IsDockedMode()) {
            ResetWindowSize1080();
        } else {
            ResetWindowSize720();
        }
    }
    OnStartGame();
}

void MainWindow::BootGameFromList(const QString& filename, StartGameType with_config) {
    BootGame(filename, ApplicationAppletParameters(), with_config);
}

bool MainWindow::OnShutdownBegin() {
    if (!emulation_running) {
        return false;
    }

    if (ui->action_Fullscreen->isChecked()) {
        HideFullscreen();
    }

    AllowOSSleep();

    // Disable unlimited frame rate and turbo/slow modes
    Settings::values.use_speed_limit.SetValue(true);
    Settings::values.current_speed_mode = Settings::SpeedMode::Standard;

    if (QtCommon::system->IsShuttingDown()) {
        status_bar_update_timer.stop();
        connect(QtCommon::emu_thread.get(), &QThread::finished, this,
                &MainWindow::OnEmulationStopped, Qt::UniqueConnection);
        return false;
    }

    if (perf_overlay) {
        perf_overlay->hide();
        perf_overlay->deleteLater();
        perf_overlay = nullptr;
    }

    QtCommon::system->SetShuttingDown(true);
    status_bar_update_timer.stop();
    LOG_INFO(Frontend, "Shutdown requested; waiting for emulation thread");
    discord_rpc->Pause();

    RequestGameExit();
    QtCommon::emu_thread->disconnect();
    QtCommon::emu_thread->SetRunning(true);

    connect(QtCommon::emu_thread.get(), &QThread::finished, this, &MainWindow::OnEmulationStopped);
    emit EmulationStopping();

    int shutdown_time = 1000;

    if (QtCommon::system->DebuggerEnabled()) {
        shutdown_time = 0;
    } else if (QtCommon::system->GetExitLocked()) {
        shutdown_time = 5000;
    }

    shutdown_timer.setSingleShot(true);
    shutdown_timer.start(shutdown_time);
    connect(&shutdown_timer, &QTimer::timeout, this, &MainWindow::OnEmulationStopTimeExpired,
            Qt::UniqueConnection);

    // Disable everything to prevent anything from being triggered here
    ui->action_Pause->setEnabled(false);
    ui->action_Restart->setEnabled(false);
    ui->action_Stop->setEnabled(false);

    return true;
}

void MainWindow::OnShutdownBeginDialog() {
    shutdown_dialog =
        new OverlayDialog(this, *QtCommon::system, QString{}, tr("Closing software..."), QString{},
                          QString{}, Qt::AlignHCenter | Qt::AlignVCenter);
    shutdown_dialog->open();
}

void MainWindow::OnEmulationStopTimeExpired() {
    if (QtCommon::emu_thread) {
        LOG_WARNING(Frontend, "The game hasn't stopped after the grace period; forcing it to stop");
        needs_restart_after_force_stop = true;
        Common::Log::Stop();
        QtCommon::emu_thread->ForceStop();
        emu_terminate_timer.setSingleShot(true);
        emu_terminate_timer.start(EmuThreadStopTimeoutMs);
        connect(&emu_terminate_timer, &QTimer::timeout, this, &MainWindow::OnEmulationStopTimeout,
                Qt::UniqueConnection);
    }
}

void MainWindow::OnEmulationStopTimeout() {
    TerminateEmulationThread();
    OnEmulationStopped();
}

void MainWindow::ShowWhatsNew() {
    const QString build = QString::fromUtf8(Common::g_build_release_tag);
    if (!build.startsWith(QStringLiteral("build-"))) {
        return; // local builds have no release notes
    }
    const QString last = QString::fromStdString(UISettings::values.last_seen_build.GetValue());
    if (last == build) {
        return;
    }
    UISettings::values.last_seen_build = build.toStdString();
    OnSaveConfig();
    if (last.isEmpty()) {
        return; // a first start, not an update
    }
    // CHEEZYEMU.md ships next to the program; its "## New in build N" section is this build's.
    QFile file(QCoreApplication::applicationDirPath() + QStringLiteral("/CHEEZYEMU.md"));
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
        return;
    }
    const QStringList lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    const QString number = build.mid(6);
    // This build's section, else the newest one (the first in the file).
    QStringList section;
    QStringList first;
    QStringList* current = nullptr;
    QStringList scratch;
    for (const QString& line : lines) {
        if (line.startsWith(QStringLiteral("## "))) {
            if (!section.isEmpty()) {
                break;
            }
            current = nullptr;
            if (line.startsWith(QStringLiteral("## New in build"))) {
                if (line.trimmed() == QStringLiteral("## New in build ") + number) {
                    current = &section;
                } else if (first.isEmpty()) {
                    current = &first;
                } else {
                    scratch.clear();
                    current = &scratch;
                }
            }
            continue;
        }
        if (current && !line.startsWith(QStringLiteral("How to use all of this"))) {
            current->append(line);
        }
    }
    if (section.isEmpty()) {
        section = first;
    }
    if (section.join(QString{}).trimmed().isEmpty()) {
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(tr("What's new in FritCheeLii %1").arg(number));
    auto* layout = new QVBoxLayout(&dialog);
    auto* header = new QLabel(tr("<b>FritCheeLii was updated to build %1.</b> Here's what changed:")
                                  .arg(number),
                              &dialog);
    auto* notes = new QTextBrowser(&dialog);
    notes->setOpenExternalLinks(true);
    notes->setMarkdown(section.join(QLatin1Char('\n')));
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    layout->addWidget(header);
    layout->addWidget(notes);
    layout->addWidget(buttons);
    dialog.resize(640, 520);
    dialog.exec();
}

void MainWindow::TerminateEmulationThread() {
    if (!QtCommon::emu_thread || !QtCommon::emu_thread->isRunning()) {
        return;
    }
    // The thread is not killed. Killing it (TerminateThread) left whatever lock it held locked
    // forever: stuck freeing the game's memory, that was Windows' memory lock, and the next thing
    // the window did froze on "Closing software..." until Task Manager ended it. The stuck thread
    // also still holds the game's memory, so CheezyEmu restarts (or, when quitting, just exits)
    // and Windows frees everything.
    LOG_ERROR(Frontend, "Emulation thread failed to stop (the last \"Shutdown:\" line above is "
                        "the step it was stuck in); {} FritCheeLii",
              close_pending ? "exiting" : "restarting");
    Common::Log::Stop();
    UISettings::SaveWindowState();
    if (!close_pending) {
        QMessageBox::warning(this, tr("FritCheeLii"),
                             tr("The game got stuck while closing, so FritCheeLii will restart to "
                                "free the memory it was using.\n\nIf this keeps happening, "
                                "please share eden_log.txt (it says where the game got stuck)."));
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
    }
    Common::Log::Stop();
#ifdef _WIN32
    // Not ExitProcess: its DLL cleanup can wait on the stuck thread too.
    TerminateProcess(GetCurrentProcess(), 0);
#endif
    std::_Exit(0);
}

void MainWindow::OnEmulationStopped() {
    if (!emulation_running) {
        return;
    }
    if (QtCommon::emu_thread && QtCommon::emu_thread->isRunning()) {
        return;
    }
    shutdown_timer.stop();
    emu_terminate_timer.stop();
    if (QtCommon::emu_thread) {
        QtCommon::emu_thread->disconnect();
        QtCommon::emu_thread->wait();
        QtCommon::emu_thread.reset();
    }

    if (shutdown_dialog) {
        shutdown_dialog->deleteLater();
        shutdown_dialog = nullptr;
    }

    emulation_running = false;

    game_list->SetReportableProgramId(report_session ? report_session->program_id : 0);

    discord_rpc->Update();
    Common::FeralGamemode::Stop();
#ifdef _WIN32
    Common::Windows::LeaveTurboPowerMode();
    UpdateWindowsPowerButton();
#endif

    // The emulation is stopped, so closing the window or not does not matter anymore
    disconnect(render_window, &GRenderWindow::Closed, this, &MainWindow::OnStopGame);

    // Update the GUI
    UpdateMenuState();

    render_window->hide();
    loading_screen->hide();
    loading_screen->Clear();
    if (game_list->IsEmpty()) {
        game_list_placeholder->show();
    } else {
        game_list->show();
    }
    game_list->SetFilterFocus();
    tas_label->clear();
    input_subsystem->GetTas()->Stop();
    OnTasStateChanged();
    render_window->FinalizeCamera();

    QtCommon::system->GetFrontendAppletHolder().SetCurrentAppletId(Service::AM::AppletId::None);

    // Enable all controllers
    QtCommon::system->HIDCore().SetSupportedStyleTag({Core::HID::NpadStyleSet::All});

    render_window->removeEventFilter(render_window);
    render_window->setAttribute(Qt::WA_Hover, false);

    UpdateWindowTitle();

    // Disable status bar updates
    status_bar_update_timer.stop();
    if (game_controls_strip != nullptr) {
        game_controls_strip->Stop();
    }
    bg_precache_label->setVisible(false);
    bg_precache_pause_btn->setVisible(false);
    shader_building_label->setVisible(false);
    res_scale_label->setVisible(false);
    emu_speed_label->setVisible(false);
    game_fps_label->setVisible(false);
    emu_frametime_label->setVisible(false);
    renderer_status_button->setEnabled(!UISettings::values.has_broken_vulkan);
    frame_gen_status_button->setEnabled(true);
    upscale_status_button->setEnabled(true);
    upscale_running = false;
    UpdateUpscaleButton();
    refresh_button->setEnabled(true);

    if (!firmware_label->text().isEmpty()) {
        firmware_label->setVisible(true);
    }

    current_game_path.clear();

    // When closing the game, destroy the GLWindow to clear the context after the game is closed
    render_window->ReleaseRenderTarget();

    // Enable game list
    game_list->setEnabled(true);

    Settings::RestoreGlobalState(QtCommon::system->IsPoweredOn());
    QtCommon::system->HIDCore().ReloadInputDevices();
    UpdateStatusButtons();
    LOG_INFO(Frontend, "Emulation cleanup completed");
    if (close_pending) {
        QTimer::singleShot(0, this, &QWidget::close);
    } else if (!boot_in_progress) {
        game_list->SetScanEnabled(true);
        game_list->PopulateAsync(UISettings::values.game_dirs);
        QTimer::singleShot(0, this, &MainWindow::OfferRecommendedSettings);
    }
    VideoCommon::ShaderWarm::SetStandaloneBuildMode(
        VideoCommon::ShaderWarm::StandaloneBuildMode::None);
}

void MainWindow::ShutdownGame() {
    if (!emulation_running) {
        return;
    }

    // TODO(crueter): make this common as well (frontend_common?)
    play_time_manager->Stop();
    OnShutdownBegin();
    OnEmulationStopTimeExpired();
    emu_terminate_timer.stop();
    if (QtCommon::emu_thread && QtCommon::emu_thread->isRunning()) {
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        connect(QtCommon::emu_thread.get(), &QThread::finished, &loop, &QEventLoop::quit);
        connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        timeout.start(EmuThreadStopTimeoutMs);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    }
    TerminateEmulationThread();
    OnEmulationStopped();
}

void MainWindow::StoreRecentFile(const QString& filename) {
    UISettings::values.recent_files.prepend(filename);
    UISettings::values.recent_files.removeDuplicates();
    while (UISettings::values.recent_files.size() > max_recent_files_item) {
        UISettings::values.recent_files.removeLast();
    }

    UpdateRecentFiles();
}

void MainWindow::UpdateRecentFiles() {
    const int num_recent_files =
        (std::min)(static_cast<int>(UISettings::values.recent_files.size()), max_recent_files_item);

    for (int i = 0; i < num_recent_files; i++) {
        const QString text = QStringLiteral("&%1. %2").arg(i + 1).arg(
            QFileInfo(UISettings::values.recent_files[i]).fileName());
        actions_recent_files[i]->setText(text);
        actions_recent_files[i]->setData(UISettings::values.recent_files[i]);
        actions_recent_files[i]->setToolTip(UISettings::values.recent_files[i]);
        actions_recent_files[i]->setVisible(true);
    }

    for (int j = num_recent_files; j < max_recent_files_item; ++j) {
        actions_recent_files[j]->setVisible(false);
    }

    // Enable the recent files menu if the list isn't empty
    ui->menu_recent_files->setEnabled(num_recent_files != 0);
}

void MainWindow::OnGameListLoadFile(QString game_path, u64 program_id) {
    auto params = ApplicationAppletParameters();
    params.program_id = program_id;

    BootGame(game_path, params);
}

// TODO(crueter): Common profile selector
void MainWindow::OnGameListOpenFolder(u64 program_id, GameListOpenTarget target,
                                      const std::string& game_path) {
    std::filesystem::path path;
    QString open_target;

    const auto [user_save_size, device_save_size] = [&game_path, &program_id] {
        const FileSys::PatchManager pm{program_id, QtCommon::system->GetFileSystemController(),
                                       QtCommon::system->GetContentProvider()};
        const auto control = pm.GetControlMetadata().first;
        if (control != nullptr) {
            return std::make_pair(control->GetDefaultNormalSaveSize(),
                                  control->GetDeviceSaveDataSize());
        } else {
            const auto file = Core::GetGameFileFromPath(QtCommon::vfs, game_path);
            const auto loader = Loader::GetLoader(*QtCommon::system, file);

            FileSys::NACP nacp{};
            loader->ReadControlData(nacp);
            return std::make_pair(nacp.GetDefaultNormalSaveSize(), nacp.GetDeviceSaveDataSize());
        }
    }();

    // Some titles (e.g. NX2 games) report no sizes in their NACP yet still create account saves
    // at runtime, so only use the device layout when it is explicitly declared.
    const bool use_device_save{device_save_size > 0 && user_save_size == 0};

    switch (target) {
    case GameListOpenTarget::SaveData: {
        open_target = tr("Save Data");
        const auto save_dir = Common::FS::GetEdenPath(Common::FS::EdenPath::SaveDir);
        auto vfs_save_dir = QtCommon::vfs->OpenDirectory(Common::FS::PathToUTF8String(save_dir),
                                                         FileSys::OpenMode::Read);

        u128 save_user_id{};
        if (!use_device_save) {
            const auto user_id = GetProfileID();
            if (user_id) {
                save_user_id = user_id->AsU128();
            }
        }

        const auto save_data_path = FileSys::SaveDataFactory::GetFullPath(
            {}, vfs_save_dir, FileSys::SaveDataSpaceId::User, FileSys::SaveDataType::Account,
            program_id, save_user_id, 0);

        path = Common::FS::ConcatPathSafe(save_dir, save_data_path);

        // Only create the folder for games that are known to need it; otherwise an empty
        // directory would be left behind in the wrong place.
        if ((user_save_size > 0 || device_save_size > 0) && !Common::FS::CreateDirs(path)) {
            LOG_ERROR(Frontend, "Unable to create the directories for save data");
        }

        break;
    }
    case GameListOpenTarget::ModData: {
        open_target = tr("Mod Data");
        path = Common::FS::GetEdenPath(Common::FS::EdenPath::LoadDir) /
               fmt::format("{:016X}", program_id);
        break;
    }
    default:
        UNIMPLEMENTED();
        break;
    }

    const QString qpath = QString::fromStdString(Common::FS::PathToUTF8String(path));
    const QDir dir(qpath);
    if (!dir.exists()) {
        QMessageBox::warning(this, tr("Error Opening %1 Folder").arg(open_target),
                             tr("Folder does not exist!"));
        return;
    }
    LOG_INFO(Frontend, "Opening {} path for program_id={:016x}", open_target.toStdString(),
             program_id);
    QDesktopServices::openUrl(QUrl::fromLocalFile(qpath));
}

static bool RomFSRawCopy(size_t total_size, size_t& read_size, QProgressDialog& dialog,
                         const FileSys::VirtualDir& src, const FileSys::VirtualDir& dest,
                         bool full) {
    if (src == nullptr || dest == nullptr || !src->IsReadable() || !dest->IsWritable())
        return false;
    if (dialog.wasCanceled())
        return false;

    std::vector<u8> buffer(CopyBufferSize);
    auto last_timestamp = std::chrono::steady_clock::now();

    const auto QtRawCopy = [&](const FileSys::VirtualFile& src_file,
                               const FileSys::VirtualFile& dest_file) {
        if (src_file == nullptr || dest_file == nullptr) {
            return false;
        }
        if (!dest_file->Resize(src_file->GetSize())) {
            return false;
        }

        for (std::size_t i = 0; i < src_file->GetSize(); i += buffer.size()) {
            if (dialog.wasCanceled()) {
                dest_file->Resize(0);
                return false;
            }

            using namespace std::literals::chrono_literals;
            const auto new_timestamp = std::chrono::steady_clock::now();

            if ((new_timestamp - last_timestamp) > 33ms) {
                last_timestamp = new_timestamp;
                dialog.setValue(
                    static_cast<int>((std::min)(read_size, total_size) * 100 / total_size));
                QCoreApplication::processEvents();
            }

            const auto read = src_file->Read(buffer.data(), buffer.size(), i);
            dest_file->Write(buffer.data(), read, i);

            read_size += read;
        }

        return true;
    };

    if (full) {
        for (const auto& file : src->GetFiles()) {
            const auto out = VfsDirectoryCreateFileWrapper(dest, file->GetName());
            if (!QtRawCopy(file, out))
                return false;
        }
    }

    for (const auto& dir : src->GetSubdirectories()) {
        const auto out = dest->CreateSubdirectory(dir->GetName());
        if (!RomFSRawCopy(total_size, read_size, dialog, dir, out, full))
            return false;
    }

    return true;
}

// TODO(crueter): All this can be transfered to qt_common
// Aldoe I need to decide re: message boxes for QML
// translations_common? strings_common? qt_strings? who knows
void MainWindow::OnGameListRemoveInstalledEntry(u64 program_id,
                                                QtCommon::Game::InstalledEntryType type) {
    const QString entry_question = [type] {
        switch (type) {
        case QtCommon::Game::InstalledEntryType::Game:
            return tr("Remove Installed Game Contents?");
        case QtCommon::Game::InstalledEntryType::Update:
            return tr("Remove Installed Game Update?");
        case QtCommon::Game::InstalledEntryType::AddOnContent:
            return tr("Remove Installed Game DLC?");
        default:
            return QStringLiteral("Remove Installed Game <Invalid Type>?");
        }
    }();

    if (!question(this, tr("Remove Entry"), entry_question, QMessageBox::Yes | QMessageBox::No,
                  QMessageBox::No)) {
        return;
    }

    // TODO(crueter): move this to QtCommon (populate async?)
    switch (type) {
    case QtCommon::Game::InstalledEntryType::Game:
        QtCommon::Game::RemoveBaseContent(program_id, type);
        [[fallthrough]];
    case QtCommon::Game::InstalledEntryType::Update:
        QtCommon::Game::RemoveUpdateContent(program_id, type);
        if (type != QtCommon::Game::InstalledEntryType::Game) {
            break;
        }
        [[fallthrough]];
    case QtCommon::Game::InstalledEntryType::AddOnContent:
        QtCommon::Game::RemoveAddOnContent(program_id, type);
        break;
    }
    Common::FS::RemoveDirRecursively(Common::FS::GetEdenPath(Common::FS::EdenPath::CacheDir) /
                                     "game_list");
    game_list->PopulateAsync(UISettings::values.game_dirs);
}

void MainWindow::OnGameListRemoveFile(u64 program_id, QtCommon::Game::GameListRemoveTarget target,
                                      const std::string& game_path) {
    const QString question = [target] {
        switch (target) {
        case QtCommon::Game::GameListRemoveTarget::GlShaderCache:
            return tr("Delete OpenGL Transferable Shader Cache?");
        case QtCommon::Game::GameListRemoveTarget::VkShaderCache:
            return tr("Delete Vulkan Transferable Shader Cache?");
        case QtCommon::Game::GameListRemoveTarget::AllShaderCache:
            return tr("Delete All Transferable Shader Caches?");
        case QtCommon::Game::GameListRemoveTarget::CustomConfiguration:
            return tr("Remove Custom Game Configuration?");
        case QtCommon::Game::GameListRemoveTarget::CacheStorage:
            return tr("Remove Cache Storage?");
        default:
            return QString{};
        }
    }();

    if (!MainWindow::question(this, tr("Remove File"), question, QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No)) {
        return;
    }

    switch (target) {
    case QtCommon::Game::GameListRemoveTarget::VkShaderCache:
        QtCommon::Game::RemoveVulkanDriverPipelineCache(program_id);
        [[fallthrough]];
    case QtCommon::Game::GameListRemoveTarget::GlShaderCache:
        QtCommon::Game::RemoveTransferableShaderCache(program_id, target);
        break;
    case QtCommon::Game::GameListRemoveTarget::AllShaderCache:
        QtCommon::Game::RemoveAllTransferableShaderCaches(program_id);
        break;
    case QtCommon::Game::GameListRemoveTarget::CustomConfiguration:
        QtCommon::Game::RemoveCustomConfiguration(program_id, game_path);
        break;
    case QtCommon::Game::GameListRemoveTarget::CacheStorage:
        QtCommon::Game::RemoveCacheStorage(program_id);
        break;
    }
}

void MainWindow::OnGameListSetPlayTime(u64 program_id) {
    const u64 current_play_time = play_time_manager->GetPlayTime(program_id);

    SetPlayTimeDialog dialog(this, current_play_time);

    if (dialog.exec() == QDialog::Accepted) {
        const u64 total_seconds = dialog.GetTotalSeconds();
        play_time_manager->SetPlayTime(program_id, total_seconds);
        game_list->PopulateAsync(UISettings::values.game_dirs);
    }
}

void MainWindow::OnGameListRemovePlayTimeData(u64 program_id) {
    if (QMessageBox::question(this, tr("Remove Play Time Data"), tr("Reset play time?"),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    play_time_manager->ResetProgramPlayTime(program_id);
    game_list->PopulateAsync(UISettings::values.game_dirs);
}

void MainWindow::OnGameListDumpRomFS(u64 program_id, const std::string& game_path,
                                     DumpRomFSTarget target) {
    const auto failed = [this] {
        QMessageBox::warning(this, tr("RomFS Extraction Failed!"),
                             tr("There was an error copying the RomFS files or the user "
                                "cancelled the operation."));
    };

    const auto loader = Loader::GetLoader(
        *QtCommon::system, QtCommon::vfs->OpenFile(game_path, FileSys::OpenMode::Read));
    if (loader == nullptr) {
        failed();
        return;
    }

    const auto& installed = QtCommon::system->GetContentProvider();

    u64 title_id{};
    FileSys::VirtualFile romfs;
    if (loader->GetFileType() == Loader::FileType::NX) {
        // An NX archive is never installed: it gives its own RomFS, update applied.
        Loader::AppLoader_NX nx_loader{*QtCommon::system,
                                       QtCommon::vfs->OpenFile(game_path, FileSys::OpenMode::Read),
                                       program_id};
        title_id = program_id;
        if (nx_loader.ReadPatchedRomFS(romfs) != Loader::ResultStatus::Success) {
            failed();
            return;
        }
    } else {
        FileSys::VirtualFile packed_update_raw{};
        loader->ReadUpdateRaw(packed_update_raw);

        u8 raw_type{};
        if (!SelectRomFSDumpTarget(installed, program_id, &title_id, &raw_type)) {
            failed();
            return;
        }

        const auto type = static_cast<FileSys::ContentRecordType>(raw_type);
        const auto base_nca = installed.GetEntry(title_id, type);
        if (!base_nca) {
            failed();
            return;
        }

        const FileSys::NCA update_nca{packed_update_raw, nullptr};
        if (type != FileSys::ContentRecordType::Program ||
            update_nca.GetStatus() != Loader::ResultStatus::ErrorMissingBKTRBaseRomFS ||
            update_nca.GetTitleId() != FileSys::GetUpdateTitleID(title_id)) {
            packed_update_raw = {};
        }

        const FileSys::PatchManager pm{title_id, QtCommon::system->GetFileSystemController(),
                                       installed};
        romfs = pm.PatchRomFS(base_nca.get(), base_nca->GetRomFS(), type, packed_update_raw, false);
    }

    const auto dump_dir =
        target == DumpRomFSTarget::Normal
            ? Common::FS::GetEdenPath(Common::FS::EdenPath::DumpDir)
            : Common::FS::GetEdenPath(Common::FS::EdenPath::SDMCDir) / "atmosphere" / "contents";
    const auto romfs_dir = fmt::format("{:016X}/romfs", title_id);

    const auto path = Common::FS::PathToUTF8String(dump_dir / romfs_dir);

    const auto out = VfsFilesystemCreateDirectoryWrapper(path, FileSys::OpenMode::ReadWrite);

    if (out == nullptr) {
        failed();
        QtCommon::vfs->DeleteDirectory(path);
        return;
    }

    bool ok = false;
    const QStringList selections{tr("Full"), tr("Skeleton")};
    const auto res = QInputDialog::getItem(
        this, tr("Select RomFS Dump Mode"),
        tr("Please select the how you would like the RomFS dumped.<br>Full will copy all of the "
           "files into the new directory while <br>skeleton will only create the directory "
           "structure."),
        selections, 0, false, &ok);
    if (!ok) {
        failed();
        QtCommon::vfs->DeleteDirectory(path);
        return;
    }

    const auto extracted = FileSys::ExtractRomFS(romfs);
    if (extracted == nullptr) {
        failed();
        return;
    }

    const auto full = res == selections.constFirst();

    // The expected required space is the size of the RomFS + 1 GiB
    const auto minimum_free_space = romfs->GetSize() + 0x40000000;

    if (full && Common::FS::GetFreeSpaceSize(path) < minimum_free_space) {
        QMessageBox::warning(this, tr("RomFS Extraction Failed!"),
                             tr("There is not enough free space at %1 to extract the RomFS. Please "
                                "free up space or select a different dump directory at "
                                "Emulation > Configure > System > Filesystem > Dump Root")
                                 .arg(QString::fromStdString(path)));
        return;
    }

    QProgressDialog progress(tr("Extracting RomFS..."), tr("Cancel"), 0, 100, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(100);
    progress.setAutoClose(false);
    progress.setAutoReset(false);

    size_t read_size = 0;

    if (RomFSRawCopy(romfs->GetSize(), read_size, progress, extracted, out, full)) {
        progress.close();
        QMessageBox::information(this, tr("RomFS Extraction Succeeded!"),
                                 tr("The operation completed successfully."));
        QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(path)));
    } else {
        progress.close();
        failed();
        QtCommon::vfs->DeleteDirectory(path);
    }
}

// END
void MainWindow::OnGameListVerifyIntegrity(const std::string& game_path) {
    QtCommon::Content::VerifyGameContents(game_path);
}

void MainWindow::OnGameListCopyTID(u64 program_id) {
    QClipboard* clipboard = QGuiApplication::clipboard();
    clipboard->setText(QString::fromStdString(fmt::format("{:016X}", program_id)));
}

void MainWindow::OnGameListCreateShortcut(u64 program_id, const std::string& game_path,
                                          const QtCommon::Game::ShortcutTarget target) {
    // Create shortcu
    std::string arguments = fmt::format("-g \"{:s}\"", game_path);

    QtCommon::Game::CreateShortcut(game_path, program_id, "", target, arguments, true);
}

void MainWindow::OnGameListOpenDirectory(const QString& directory) {
    // TODO(crueter): QtCommon
    std::filesystem::path fs_path;
    if (directory == QStringLiteral("SDMC")) {
        fs_path =
            Common::FS::GetEdenPath(Common::FS::EdenPath::SDMCDir) / "Nintendo/Contents/registered";
    } else if (directory == QStringLiteral("UserNAND")) {
        fs_path =
            Common::FS::GetEdenPath(Common::FS::EdenPath::NANDDir) / "user/Contents/registered";
    } else if (directory == QStringLiteral("SysNAND")) {
        fs_path =
            Common::FS::GetEdenPath(Common::FS::EdenPath::NANDDir) / "system/Contents/registered";
    } else {
        fs_path = directory.toStdString();
    }

    const auto qt_path = QString::fromStdString(Common::FS::PathToUTF8String(fs_path));

    if (!Common::FS::IsDir(fs_path)) {
        QMessageBox::critical(this, tr("Error Opening %1").arg(qt_path),
                              tr("Folder does not exist!"));
        return;
    }

    QDesktopServices::openUrl(QUrl::fromLocalFile(qt_path));
}

void MainWindow::OnGameListAddDirectory() {
    const QString dir_path = QFileDialog::getExistingDirectory(this, tr("Select Directory"));
    if (dir_path.isEmpty()) {
        return;
    }

    UISettings::GameDir game_dir{dir_path.toStdString(), false, true};
    if (!UISettings::values.game_dirs.contains(game_dir)) {
        UISettings::values.game_dirs.append(game_dir);
        game_list->PopulateAsync(UISettings::values.game_dirs);
    } else {
        LOG_WARNING(Frontend, "Selected directory is already in the game list");
    }

    OnSaveConfig();
}

void MainWindow::OnGameListShowList(bool show) {
    if (emulation_running && ui->action_Single_Window_Mode->isChecked())
        return;
    game_list->setVisible(show);
    game_list_placeholder->setVisible(!show);
};

void MainWindow::OnGameListOpenPerGameProperties(const std::string& file) {
    u64 title_id{};
    {
        const auto v_file = Core::GetGameFileFromPath(QtCommon::vfs, file);
        const auto loader = Loader::GetLoader(*QtCommon::system, v_file);

        if (loader == nullptr || loader->ReadProgramId(title_id) != Loader::ResultStatus::Success) {
            QMessageBox::information(this, tr("Properties"),
                                     tr("The game properties could not be loaded."));
            return;
        }
    }

    OpenPerGameConfiguration(title_id, file);
}

void MainWindow::OnLinkToRyujinx(const u64& program_id) {
    namespace fs = std::filesystem;

    fs::path ryu_dir;

    // find an existing Ryujinx linked path in config.ini; if it exists, use it as a "hint"
    // If it's not defined in config.ini, use default
    const fs::path existing_path =
        UISettings::values.ryujinx_link_paths
            .value(program_id, QDir(Common::FS::GetLegacyPath(Common::FS::RyujinxDir)))
            .filesystemAbsolutePath();

    // this function also prompts the user to manually specify a portable location
    ryu_dir = QtCommon::FS::GetRyujinxSavePath(existing_path, program_id);

    if (ryu_dir.empty())
        return;

    const std::string user_id = GetProfileIDString();
    if (user_id.empty())
        return;

    const std::string hex_program = fmt::format("{:016X}", program_id);

    const fs::path eden_dir = FrontendCommon::DataManager::GetDataDir(
                                  FrontendCommon::DataManager::DataDir::Saves, user_id) /
                              hex_program;

    // CheckUnlink basically just checks to see if one or both are linked, and prompts the user to
    // unlink if this is the case.
    // If it returns false, neither dir is linked so it's fine to continue
    if (!QtCommon::FS::CheckUnlink(eden_dir, ryu_dir)) {
        RyujinxDialog dialog(eden_dir, ryu_dir, this);
        if (dialog.exec() == QDialog::Accepted) {
            UISettings::values.ryujinx_link_paths.insert(
                program_id,
                QString::fromStdString(Common::FS::GetRyuPathFromSavePath(ryu_dir).string()));
        }
    } else {
        UISettings::values.ryujinx_link_paths.remove(program_id);
    }

    config->SaveAllValues();
}

void MainWindow::OnMenuLoadFile() {
    if (is_load_file_select_active) {
        return;
    }

    is_load_file_select_active = true;
    const QString extensions =
        QStringLiteral("*.")
            .append(QtCommon::supported_file_extensions.join(QStringLiteral(" *.")))
            .append(QStringLiteral(" main"));
    const QString file_filter = tr("Switch Executable (%1);;All Files (*.*)",
                                   "%1 is an identifier for the Switch executable file extensions.")
                                    .arg(extensions);
    const QString filename = QFileDialog::getOpenFileName(
        this, tr("Load File"), QString::fromStdString(UISettings::values.roms_path), file_filter);
    is_load_file_select_active = false;

    if (filename.isEmpty()) {
        return;
    }

    UISettings::values.roms_path = QFileInfo(filename).path().toStdString();
    BootGame(filename, ApplicationAppletParameters());
}

void MainWindow::OnMenuLoadFolder() {
    const QString dir_path =
        QFileDialog::getExistingDirectory(this, tr("Open Extracted ROM Directory"));

    if (dir_path.isNull()) {
        return;
    }

    const QDir dir{dir_path};
    const QStringList matching_main = dir.entryList({QStringLiteral("main")}, QDir::Files);
    if (matching_main.size() == 1) {
        BootGame(dir.path() + QDir::separator() + matching_main[0], ApplicationAppletParameters());
    } else {
        QMessageBox::warning(this, tr("Invalid Directory Selected"),
                             tr("The directory you have selected does not contain a 'main' file."));
    }
}

void MainWindow::IncrementInstallProgress() {
    install_progress->setValue(install_progress->value() + 1);
}

void MainWindow::OnMenuInstallToNAND() {
    const QString file_filter =
        tr("Installable Switch File (*.nca *.nsp *.nsz *.xci *.xcz);;Nintendo Content Archive "
           "(*.nca);;Nintendo Submission Package (*.nsp *.nsz);;NX Cartridge "
           "Image (*.xci *.xcz)");

    QStringList filenames = QFileDialog::getOpenFileNames(
        this, tr("Install Files"), QString::fromStdString(UISettings::values.roms_path),
        file_filter);

    if (filenames.isEmpty()) {
        return;
    }

    InstallDialog installDialog(this, filenames);
    if (installDialog.exec() == QDialog::Rejected) {
        return;
    }

    const QStringList files = installDialog.GetFiles();

    if (files.isEmpty()) {
        return;
    }

    // Save folder location of the first selected file
    UISettings::values.roms_path = QFileInfo(filenames[0]).path().toStdString();

    int remaining = filenames.size();

    // This would only overflow above 2^51 bytes (2.252 PB)
    int total_size = 0;
    for (const QString& file : files) {
        total_size += static_cast<int>(QFile(file).size() / CopyBufferSize);
    }
    if (total_size < 0) {
        LOG_CRITICAL(Frontend, "Attempting to install too many files, aborting.");
        return;
    }

    QStringList new_files{};         // Newly installed files that do not yet exist in the NAND
    QStringList overwritten_files{}; // Files that overwrote those existing in the NAND
    QStringList failed_files{};      // Files that failed to install due to errors
    bool detected_base_install{};    // Whether a base game was attempted to be installed

    ui->action_Install_File_NAND->setEnabled(false);

    install_progress = new QProgressDialog(QString{}, tr("Cancel"), 0, total_size, this);
    install_progress->setWindowFlags(windowFlags() & ~Qt::WindowMaximizeButtonHint);
    install_progress->setAttribute(Qt::WA_DeleteOnClose, true);
    install_progress->setFixedWidth(installDialog.GetMinimumWidth() + 40);
    install_progress->show();

    for (const QString& file : files) {
        install_progress->setWindowTitle(tr("%n file(s) remaining", "", remaining));
        install_progress->setLabelText(
            tr("Installing file \"%1\"...").arg(QFileInfo(file).fileName()));

        QFuture<ContentManager::InstallResult> future;
        ContentManager::InstallResult result;

        if (file.endsWith(QStringLiteral("nsp"), Qt::CaseInsensitive) ||
            file.endsWith(QStringLiteral("nsz"), Qt::CaseInsensitive) ||
            file.endsWith(QStringLiteral("xci"), Qt::CaseInsensitive) ||
            file.endsWith(QStringLiteral("xcz"), Qt::CaseInsensitive)) {
            const auto progress_callback = [this](size_t size, size_t progress) {
                emit UpdateInstallProgress();
                if (install_progress->wasCanceled()) {
                    return true;
                }
                return false;
            };
            future = QtConcurrent::run([&file, progress_callback] {
                return ContentManager::InstallNSP(*QtCommon::system, *QtCommon::vfs,
                                                  file.toStdString(), progress_callback);
            });

            while (!future.isFinished()) {
                QCoreApplication::processEvents();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }

            result = future.result();

        } else {
            result = InstallNCA(file);
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));

        switch (result) {
        case ContentManager::InstallResult::Success:
            new_files.append(QFileInfo(file).fileName());
            break;
        case ContentManager::InstallResult::Overwrite:
            overwritten_files.append(QFileInfo(file).fileName());
            break;
        case ContentManager::InstallResult::Failure:
            failed_files.append(QFileInfo(file).fileName());
            break;
        case ContentManager::InstallResult::BaseInstallAttempted:
            failed_files.append(QFileInfo(file).fileName());
            detected_base_install = true;
            break;
        }

        --remaining;
    }

    install_progress->close();

    if (detected_base_install) {
        QMessageBox::warning(
            this, tr("Install Results"),
            tr("To avoid possible conflicts, we discourage users from installing base games to the "
               "NAND.\nPlease, only use this feature to install updates and DLC."));
    }

    const QString install_results =
        (new_files.isEmpty() ? QString{}
                             : tr("%n file(s) were newly installed\n", "", new_files.size())) +
        (overwritten_files.isEmpty()
             ? QString{}
             : tr("%n file(s) were overwritten\n", "", overwritten_files.size())) +
        (failed_files.isEmpty() ? QString{}
                                : tr("%n file(s) failed to install\n", "", failed_files.size()));

    QMessageBox::information(this, tr("Install Results"), install_results);
    Common::FS::RemoveDirRecursively(Common::FS::GetEdenPath(Common::FS::EdenPath::CacheDir) /
                                     "game_list");
    game_list->PopulateAsync(UISettings::values.game_dirs);
    ui->action_Install_File_NAND->setEnabled(true);
}

ContentManager::InstallResult MainWindow::InstallNCA(const QString& filename) {
    const QStringList tt_options{tr("System Application"),
                                 tr("System Archive"),
                                 tr("System Application Update"),
                                 tr("Firmware Package (Type A)"),
                                 tr("Firmware Package (Type B)"),
                                 tr("Game"),
                                 tr("Game Update"),
                                 tr("Game DLC"),
                                 tr("Delta Title")};
    bool ok;
    const auto item = QInputDialog::getItem(
        this, tr("Select NCA Install Type..."),
        tr("Please select the type of title you would like to install this NCA as:\n(In "
           "most instances, the default 'Game' is fine.)"),
        tt_options, 5, false, &ok);

    auto index = tt_options.indexOf(item);
    if (!ok || index == -1) {
        QMessageBox::warning(this, tr("Failed to Install"),
                             tr("The title type you selected for the NCA is invalid."));
        return ContentManager::InstallResult::Failure;
    }

    // If index is equal to or past Game, add the jump in TitleType.
    if (index >= 5) {
        index += static_cast<size_t>(FileSys::TitleType::Application) -
                 static_cast<size_t>(FileSys::TitleType::FirmwarePackageB);
    }

    const bool is_application = index >= static_cast<s32>(FileSys::TitleType::Application);
    const auto& fs_controller = QtCommon::system->GetFileSystemController();
    auto* registered_cache = is_application ? fs_controller.GetUserNANDContents()
                                            : fs_controller.GetSystemNANDContents();

    const auto progress_callback = [this](size_t size, size_t progress) {
        emit UpdateInstallProgress();
        if (install_progress->wasCanceled()) {
            return true;
        }
        return false;
    };
    return ContentManager::InstallNCA(*QtCommon::vfs, filename.toStdString(), *registered_cache,
                                      static_cast<FileSys::TitleType>(index), progress_callback);
}

void MainWindow::OnMenuRecentFile() {
    QAction* action = qobject_cast<QAction*>(sender());
    assert(action);

    const QString filename = action->data().toString();
    if (QFileInfo::exists(filename)) {
        BootGame(filename, ApplicationAppletParameters());
    } else {
        // Display an error message and remove the file from the list.
        QMessageBox::information(this, tr("File not found"),
                                 tr("File \"%1\" not found").arg(filename));

        UISettings::values.recent_files.removeOne(filename);
        UpdateRecentFiles();
    }
}

void MainWindow::OnStartGame() {
    PreventOSSleep();

    QtCommon::emu_thread->SetRunning(true);

    UpdateMenuState();
    OnTasStateChanged();

    play_time_manager->SetProgramId(QtCommon::system->GetApplicationProcessProgramID());
    play_time_manager->Start();

    discord_rpc->Update();
    Common::FeralGamemode::Start();
}

void MainWindow::OnRestartGame() {
    if (!QtCommon::system->IsPoweredOn()) {
        return;
    }

    if (ConfirmShutdownGame()) {
        // Make a copy since ShutdownGame edits game_path
        const auto current_game = QString(current_game_path);
        ShutdownGame();
        BootGame(current_game, ApplicationAppletParameters());
    }
}

void MainWindow::OnPauseGame() {
    QtCommon::emu_thread->SetRunning(false);
    play_time_manager->Stop();
    UpdateMenuState();
    AllowOSSleep();
    Common::FeralGamemode::Stop();
}

void MainWindow::OnPauseContinueGame() {
    if (emulation_running) {
        if (QtCommon::emu_thread->IsRunning()) {
            OnPauseGame();
        } else {
            OnStartGame();
        }
    }
}

void MainWindow::OnStopGame() {
    if (ConfirmShutdownGame()) {
        play_time_manager->Stop();
        if (OnShutdownBegin()) {
            OnShutdownBeginDialog();
        } else {
            OnEmulationStopped();
        }
    }
}

bool MainWindow::ConfirmShutdownGame() {
    if (UISettings::values.confirm_before_stopping.GetValue() == ConfirmStop::Ask_Always) {
        if (QtCommon::system->GetExitLocked()) {
            if (!ConfirmForceLockedExit()) {
                return false;
            }
        } else {
            if (!ConfirmChangeGame()) {
                return false;
            }
        }
    } else {
        if (UISettings::values.confirm_before_stopping.GetValue() ==
                ConfirmStop::Ask_Based_On_Game &&
            QtCommon::system->GetExitLocked()) {
            if (!ConfirmForceLockedExit()) {
                return false;
            }
        }
    }
    return true;
}

void MainWindow::OnLoadComplete() {
    loading_screen->OnLoadComplete();

    perf_overlay = new PerformanceOverlay(this);
    perf_overlay->setVisible(ui->action_Show_Performance_Overlay->isChecked());

    connect(perf_overlay, &PerformanceOverlay::closed, perf_overlay,
            [this]() { ui->action_Show_Performance_Overlay->setChecked(false); });
}

void MainWindow::OnExecuteProgram(std::size_t program_index) {
    const u64 previous_program_id = QtCommon::system->GetApplicationProcessProgramID();

    const auto current_path =
        QString::fromStdString(QtCommon::system->GetCurrentApplicationFilePath());

    LOG_INFO(Frontend, "ExecuteProgram requested, program_index={} previous_program_id={:016X}",
             program_index, previous_program_id);

    ShutdownGame();

    auto params = ApplicationAppletParameters();
    params.program_index = static_cast<s32>(program_index);
    params.launch_type = Service::AM::LaunchType::ApplicationInitiated;

    if (previous_program_id > static_cast<u64>(Service::AM::AppletProgramId::MaxProgramId)) {
        params.previous_program_index =
            static_cast<s32>(previous_program_id - FileSys::GetBaseTitleID(previous_program_id));
        params.program_id = previous_program_id;
    }

    const auto filename = current_path.isEmpty() ? last_filename_booted : current_path;

    LOG_DEBUG(Frontend, "ExecuteProgram booting from path: {}", filename.toStdString());

    BootGame(filename, params);
}

void MainWindow::OnExit() {
    ShutdownGame();
}

void MainWindow::OnSaveConfig() {
    QtCommon::system->ApplySettings();
    config->SaveAllValues();
}

void MainWindow::ErrorDisplayDisplayError(QString error_code, QString error_text) {
    error_applet = new OverlayDialog(render_window, *QtCommon::system, error_code, error_text,
                                     QString{}, tr("OK"), Qt::AlignLeft | Qt::AlignVCenter);
    SCOPE_EXIT {
        error_applet->deleteLater();
        error_applet = nullptr;
    };
    error_applet->exec();

    emit ErrorDisplayFinished();
}

void MainWindow::ErrorDisplayRequestExit() {
    if (error_applet) {
        error_applet->reject();
    }
}

void MainWindow::OnMenuReportCompatibility() {
    QtCommon::Frontend::Critical(
        tr("Function Disabled"),
        tr("Compatibility list reporting is currently disabled. Check back later!"));

    // #if defined(ARCHITECTURE_x86_64) && !defined(__APPLE__)
    //     const auto& caps = g_cpu_caps;
    //     const bool has_fma = caps.fma;
    //     const auto processor_count = std::thread::hardware_concurrency();
    //     const bool has_4threads = processor_count == 0 || processor_count >= 4;
    //     const bool has_8gb_ram = Common::GetMemInfo().TotalPhysicalMemory >= 8_GiB;
    //     const bool has_broken_vulkan = UISettings::values.has_broken_vulkan;

    //     if (!has_fma || !has_4threads || !has_8gb_ram || has_broken_vulkan) {
    //         QMessageBox::critical(this, tr("Hardware requirements not met"),
    //                               tr("Your system does not meet the recommended hardware
    //                               requirements. "
    //                                  "Compatibility reporting has been disabled."));
    //         return;
    //     }

    //     if (!Settings::values.eden_token.GetValue().empty() &&
    //         !Settings::values.eden_username.GetValue().empty()) {
    //     } else {
    //         QMessageBox::critical(
    //             this, tr("Missing yuzu Account"),
    //             tr("In order to submit a game compatibility test case, you must set up your web
    //             token "
    //                "and "
    //                "username.<br><br/>To link your eden account, go to Emulation &gt;
    //                Configuration "
    //                "&gt; "
    //                "Web."));
    //     }
    // #else
    //     QMessageBox::critical(this, tr("Hardware requirements not met"),
    //                           tr("Your system does not meet the recommended hardware
    //                           requirements. "
    //                              "Compatibility reporting has been disabled."));
    // #endif
}

void MainWindow::OpenURL(const QUrl& url) {
    const bool open = QDesktopServices::openUrl(url);
    if (!open) {
        QMessageBox::warning(this, tr("Error opening URL"),
                             tr("Unable to open the URL \"%1\".").arg(url.toString()));
    }
}

void MainWindow::OnOpenModsPage() {
    OpenURL(QUrl(QStringLiteral("https://github.com/eden-emulator/yuzu-mod-archive")));
}

void MainWindow::OnOpenUserHandbook() {
    OpenURL(QUrl(QStringLiteral("https://git.eden-emu.dev/eden-emu/eden/src/branch/master/docs/user/README.md")));
}

void MainWindow::ToggleFullscreen() {
    if (!emulation_running) {
        return;
    }
    if (ui->action_Fullscreen->isChecked()) {
        ShowFullscreen();
    } else {
        HideFullscreen();
    }
}

// We're going to return the screen that the given window has the most pixels on
static QScreen* GuessCurrentScreen(QWidget* window) {
    const QList<QScreen*> screens = QGuiApplication::screens();
    return *std::max_element(
        screens.cbegin(), screens.cend(), [window](const QScreen* left, const QScreen* right) {
            const QSize left_size = left->geometry().intersected(window->geometry()).size();
            const QSize right_size = right->geometry().intersected(window->geometry()).size();
            return (left_size.height() * left_size.width()) <
                   (right_size.height() * right_size.width());
        });
}

bool MainWindow::UsingExclusiveFullscreen() {
    return Settings::values.fullscreen_mode.GetValue() == Settings::FullscreenMode::Exclusive ||
           QGuiApplication::platformName() == QStringLiteral("wayland") ||
           QGuiApplication::platformName() == QStringLiteral("wayland-egl");
}

void MainWindow::ShowFullscreen() {
    const auto show_fullscreen = [this](QWidget* window) {
#ifdef _WIN32
        window->showFullScreen();
        window->raise();
        window->activateWindow();
        return;
#else
        if (UsingExclusiveFullscreen()) {
            window->showFullScreen();
            return;
        }
        window->hide();
        window->setWindowFlags(window->windowFlags() | Qt::FramelessWindowHint);
        const auto screen_geometry = GuessCurrentScreen(window)->geometry();
        window->setGeometry(screen_geometry);
        window->raise();
        window->showNormal();
#endif
    };

    if (ui->action_Single_Window_Mode->isChecked()) {
        UISettings::values.geometry = saveGeometry();

        ui->menubar->hide();
        statusBar()->hide();

        show_fullscreen(this);
    } else {
        UISettings::values.renderwindow_geometry = render_window->saveGeometry();
        show_fullscreen(render_window);
    }
}

void MainWindow::HideFullscreen() {
    if (ui->action_Single_Window_Mode->isChecked()) {
#ifdef _WIN32
        showNormal();
        restoreGeometry(UISettings::values.geometry);
#else
        if (UsingExclusiveFullscreen()) {
            showNormal();
            restoreGeometry(UISettings::values.geometry);
        } else {
            hide();
            setWindowFlags(windowFlags() & ~Qt::FramelessWindowHint);
            restoreGeometry(UISettings::values.geometry);
            raise();
            show();
        }
#endif

        statusBar()->setVisible(ui->action_Show_Status_Bar->isChecked());
        ui->menubar->show();
    } else {
#ifdef _WIN32
        render_window->showNormal();
        render_window->restoreGeometry(UISettings::values.renderwindow_geometry);
#else
        if (UsingExclusiveFullscreen()) {
            render_window->showNormal();
            render_window->restoreGeometry(UISettings::values.renderwindow_geometry);
        } else {
            render_window->hide();
            render_window->setWindowFlags(windowFlags() & ~Qt::FramelessWindowHint);
            render_window->restoreGeometry(UISettings::values.renderwindow_geometry);
            render_window->raise();
            render_window->show();
        }
#endif
    }
}

void MainWindow::ToggleWindowMode() {
    if (ui->action_Single_Window_Mode->isChecked()) {
        // Render in the main window...
        render_window->BackupGeometry();
        ui->horizontalLayout->addWidget(render_window);
        render_window->setFocusPolicy(Qt::StrongFocus);
        if (emulation_running) {
            render_window->setVisible(true);
            render_window->setFocus();
            game_list->hide();
        }

    } else {
        // Render in a separate window...
        ui->horizontalLayout->removeWidget(render_window);
        render_window->setParent(nullptr);
        render_window->setFocusPolicy(Qt::NoFocus);
        if (emulation_running) {
            render_window->setVisible(true);
            render_window->RestoreGeometry();
            game_list->show();
        }
    }
}

void MainWindow::ResetWindowSize(u32 width, u32 height) {
    const auto aspect_ratio = Layout::EmulationAspectRatio(Settings::values.aspect_ratio.GetValue(),
                                                           float(height) / width);
    const bool single_window = ui->action_Single_Window_Mode->isChecked();
    // Resizing a maximized window leaves it marked as maximized at the new size, stuck in a corner.
    if (single_window && (isMaximized() || isFullScreen())) {
        return;
    } else if (!single_window && render_window->isMaximized()) {
        // A stopped game hides the render window; showNormal() would show it again.
        if (render_window->isHidden()) {
            render_window->setWindowState(render_window->windowState() & ~Qt::WindowMaximized);
        } else {
            render_window->showNormal();
        }
    }
    const bool show_status_bar = ui->action_Show_Status_Bar->isChecked();
    const auto status_bar_height = (single_window && show_status_bar) ? statusBar()->height() : 0;
    const auto menu_bar_height = single_window ? menuBar()->height() : 0;
    const auto extra_height = menu_bar_height + status_bar_height;

    auto* current_screen = this->screen();
    if (!current_screen) {
        current_screen = QGuiApplication::primaryScreen();
    }
    const auto available = current_screen ? current_screen->availableGeometry() : QRect();

    u32 target_h = height;
    u32 target_w = static_cast<u32>(std::round(height / aspect_ratio));

    if (!available.isEmpty()) {
        const int max_w = available.width();
        const int max_h = available.height() - extra_height;
        if (max_w > 0 && max_h > 0 &&
            (target_w > static_cast<u32>(max_w) || target_h > static_cast<u32>(max_h))) {
            const float scale = (std::min)(float(max_w) / target_w, float(max_h) / target_h);
            target_w = (std::max)(1U, static_cast<u32>(std::round(target_w * scale)));
            target_h = (std::max)(1U, static_cast<u32>(std::round(target_h * scale)));
        }
    }

    if (!single_window) {
        render_window->resize(target_w, target_h);
    } else {
        resize(target_w, target_h + extra_height);
    }
}

void MainWindow::ResetWindowSize720() {
    ResetWindowSize(Layout::ScreenUndocked::Width, Layout::ScreenUndocked::Height);
}

void MainWindow::ResetWindowSize900() {
    ResetWindowSize(1600U, 900U);
}

void MainWindow::ResetWindowSize1080() {
    ResetWindowSize(Layout::ScreenDocked::Width, Layout::ScreenDocked::Height);
}

void MainWindow::SetGameListMode(Settings::GameListMode mode) {
    if (FritchiiUi::Enabled()) {
        mode = Settings::GameListMode::TreeView;
    }
    ui->action_Grid_View->setChecked(mode == Settings::GameListMode::GridView);
    ui->action_Tree_View->setChecked(mode == Settings::GameListMode::TreeView);
    ui->action_Carousel_View->setChecked(mode == Settings::GameListMode::CarouselView);

    UISettings::values.game_list_mode = mode;
    ui->action_Show_Game_Name->setEnabled(mode != Settings::GameListMode::TreeView);

    CheckIconSize();
    game_list->ResetViewMode();
}

void MainWindow::SetGridView() {
    SetGameListMode(Settings::GameListMode::GridView);
}

void MainWindow::SetTreeView() {
    SetGameListMode(Settings::GameListMode::TreeView);
}

void MainWindow::SetCarouselView() {
    SetGameListMode(Settings::GameListMode::CarouselView);
}

void MainWindow::CheckIconSize() {
    // When in grid/carousel view mode, with text off
    // there is no point in having icons turned off
    auto actions = game_size_actions->actions();
    if (UISettings::values.game_list_mode.GetValue() != Settings::GameListMode::TreeView &&
        !UISettings::values.show_game_name.GetValue()) {
        u32 newSize = UISettings::values.game_icon_size.GetValue();
        if (newSize == 0) {
            newSize = 64;
            UISettings::values.game_icon_size.SetValue(newSize);
        }

        // Then disable the "none" action and update that menu.
        for (size_t i = 0; i < default_game_icon_sizes.size(); i++) {
            const auto current_size = newSize;
            const auto size = default_game_icon_sizes[i].first;
            if (current_size == size)
                actions.at(i)->setChecked(true);
        }

        // Update this if you add anything before None.
        actions.at(0)->setEnabled(false);
    } else {
        actions.at(0)->setEnabled(true);
    }
}

void MainWindow::ToggleShowGameName() {
    auto& setting = UISettings::values.show_game_name;
    const bool newValue = !setting.GetValue();
    ui->action_Show_Game_Name->setChecked(newValue);
    setting.SetValue(newValue);

    CheckIconSize();

    game_list->UpdateIconSizes();
    game_list->RefreshGameDirectory();
}

void MainWindow::OnConfigure() {
    const auto old_theme = UISettings::values.theme;
    const bool old_discord_presence = UISettings::values.enable_discord_presence.GetValue();
    const auto old_language_index = Settings::values.language_index.GetValue();
    const bool old_gamemode = UISettings::values.enable_gamemode.GetValue();
#ifdef _WIN32
    const bool old_win_turbo = UISettings::values.windows_turbo_power.GetValue();
#endif
#ifdef __unix__
    const bool old_force_x11 = UISettings::values.gui_force_x11.GetValue();
#endif

    Settings::SetConfiguringGlobal(true);
    ConfigureDialog configure_dialog(this, hotkey_registry, input_subsystem.get(),
                                     vk_device_records, *QtCommon::system,
                                     !multiplayer_state->IsHostingPublicRoom());
    connect(&configure_dialog, &ConfigureDialog::LanguageChanged, this,
            &MainWindow::OnLanguageChanged);
    connect(&configure_dialog, &ConfigureDialog::ExternalContentDirsChanged, this,
            &MainWindow::OnGameListRefresh);

    const auto result = configure_dialog.exec();
    if (configure_dialog.BestSettingsRequested()) {
        // "Find Best Settings for This PC" closed the window without applying what was in it.
        QTimer::singleShot(0, this, &MainWindow::OnApplyRecommendedSettings);
    }
    if (result != QDialog::Accepted && !UISettings::values.configuration_applied &&
        !UISettings::values.reset_to_defaults) {
        // Runs if the user hit Cancel or closed the window, and did not ever press the Apply button
        // or `Reset to Defaults` button
        return;
    } else if (result == QDialog::Accepted) {
        // Only apply new changes if user hit Okay
        // This is here to avoid applying changes if the user hit Apply, made some changes, then hit
        // Cancel
        configure_dialog.ApplyConfiguration();
    } else if (UISettings::values.reset_to_defaults) {
        LOG_INFO(Frontend, "Resetting all settings to defaults");
        if (!Common::FS::RemoveFile(config->GetConfigFilePath())) {
            LOG_WARNING(Frontend, "Failed to remove configuration file");
        }
        if (!Common::FS::RemoveDirContentsRecursively(
                Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "custom")) {
            LOG_WARNING(Frontend, "Failed to remove custom configuration files");
        }
        if (!Common::FS::RemoveDirRecursively(
                Common::FS::GetEdenPath(Common::FS::EdenPath::CacheDir) / "game_list")) {
            LOG_WARNING(Frontend, "Failed to remove game metadata cache files");
        }

        // Explicitly save the game directories, since reinitializing config does not explicitly do
        // so.
        QVector<UISettings::GameDir> old_game_dirs = std::move(UISettings::values.game_dirs);
        QVector<u64> old_favorited_ids = std::move(UISettings::values.favorited_ids);

        Settings::values.disabled_addons.clear();

        config = std::make_unique<QtConfig>();
        UISettings::values.reset_to_defaults = false;

        UISettings::values.game_dirs = std::move(old_game_dirs);
        UISettings::values.favorited_ids = std::move(old_favorited_ids);

        InitializeRecentFileMenuActions();

        SetDefaultUIGeometry();
        RestoreUIState();
    }
    InitializeHotkeys();

    if (UISettings::values.theme != old_theme) {
        UpdateUITheme();
    }
    if (UISettings::values.enable_discord_presence.GetValue() != old_discord_presence) {
        SetDiscordEnabled(UISettings::values.enable_discord_presence.GetValue());
    }
    if (UISettings::values.enable_gamemode.GetValue() != old_gamemode) {
        SetGamemodeEnabled(UISettings::values.enable_gamemode.GetValue());
    }
#ifdef _WIN32
    if (UISettings::values.windows_turbo_power.GetValue() != old_win_turbo) {
        if (emulation_running) {
            if (UISettings::values.windows_turbo_power.GetValue()) {
                Common::Windows::EnterTurboPowerMode();
            } else {
                Common::Windows::LeaveTurboPowerMode();
            }
        }
        UpdateWindowsPowerButton();
    }
#endif
#ifdef __unix__
    if (UISettings::values.gui_force_x11.GetValue() != old_force_x11) {
        GraphicsBackend::SetForceX11(UISettings::values.gui_force_x11.GetValue());
    }
#endif

    if (!multiplayer_state->IsHostingPublicRoom()) {
        multiplayer_state->UpdateCredentials();
    }

    emit UpdateThemedIcons();

    const auto reload = UISettings::values.is_game_list_reload_pending.exchange(false);
    if (reload || Settings::values.language_index.GetValue() != old_language_index) {
        game_list->PopulateAsync(UISettings::values.game_dirs);
    }

    UISettings::values.configuration_applied = false;

    config->SaveAllValues();

    if ((UISettings::values.hide_mouse || Settings::values.mouse_panning) && emulation_running) {
        render_window->installEventFilter(render_window);
        render_window->setAttribute(Qt::WA_Hover, true);
    } else {
        render_window->removeEventFilter(render_window);
        render_window->setAttribute(Qt::WA_Hover, false);
    }

    if (UISettings::values.hide_mouse) {
        mouse_hide_timer.start();
    }

    // Restart camera config
    if (emulation_running) {
        render_window->FinalizeCamera();
        render_window->InitializeCamera();
    }

    if (!UISettings::values.has_broken_vulkan) {
        renderer_status_button->setEnabled(!emulation_running);
    }

    UpdateStatusButtons();
    controller_dialog->refreshConfiguration();
    QtCommon::system->ApplySettings();
}

void MainWindow::OnConfigureTas() {
    ConfigureTasDialog dialog(this);
    const auto result = dialog.exec();

    if (result != QDialog::Accepted && !UISettings::values.configuration_applied) {
        Settings::RestoreGlobalState(QtCommon::system->IsPoweredOn());
        return;
    } else if (result == QDialog::Accepted) {
        dialog.ApplyConfiguration();
        OnSaveConfig();
    }
}

void MainWindow::OnTasStartStop() {
    if (!emulation_running) {
        return;
    }

    // Disable system buttons to prevent TAS from executing a hotkey
    auto* controller =
        QtCommon::system->HIDCore().GetEmulatedController(Core::HID::NpadIdType::Player1);
    controller->ResetSystemButtons();

    input_subsystem->GetTas()->StartStop();
    OnTasStateChanged();
}

void MainWindow::OnTasRecord() {
    if (!emulation_running) {
        return;
    }
    if (is_tas_recording_dialog_active) {
        return;
    }

    // Disable system buttons to prevent TAS from recording a hotkey
    auto* controller =
        QtCommon::system->HIDCore().GetEmulatedController(Core::HID::NpadIdType::Player1);
    controller->ResetSystemButtons();

    const bool is_recording = input_subsystem->GetTas()->Record();
    if (!is_recording) {
        if (Settings::values.tas_show_recording_dialog.GetValue()) {
            is_tas_recording_dialog_active = true;

            bool answer = question(this, tr("TAS Recording"), tr("Overwrite file of player 1?"),
                                   QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);

            input_subsystem->GetTas()->SaveRecording(answer);
            is_tas_recording_dialog_active = false;
        } else {
            input_subsystem->GetTas()->SaveRecording(true);
        }
    }
    OnTasStateChanged();
}

void MainWindow::OnTasReset() {
    input_subsystem->GetTas()->Reset();
}

void MainWindow::OnToggleDockedMode() {
    const bool is_docked = Settings::IsDockedMode();
    auto* player_1 =
        QtCommon::system->HIDCore().GetEmulatedController(Core::HID::NpadIdType::Player1);
    auto* handheld =
        QtCommon::system->HIDCore().GetEmulatedController(Core::HID::NpadIdType::Handheld);

    if (!is_docked && handheld->IsConnected()) {
        QMessageBox::warning(this, tr("Invalid config detected"),
                             tr("Handheld controller can't be used on docked mode. Pro "
                                "controller will be selected."));
        handheld->Disconnect();
        player_1->SetNpadStyleIndex(Core::HID::NpadStyleIndex::Fullkey);
        player_1->Connect();
        controller_dialog->refreshConfiguration();
    }

    Settings::values.use_docked_mode.SetValue(is_docked ? Settings::ConsoleMode::Handheld
                                                        : Settings::ConsoleMode::Docked);
    UpdateDockedButton();
    OnDockedModeChanged(is_docked, !is_docked, *QtCommon::system);
}

void MainWindow::OnToggleGpuAccuracy() {
    switch (Settings::values.gpu_accuracy.GetValue()) {
    case Settings::GpuAccuracy::Low:
        Settings::values.gpu_accuracy.SetValue(Settings::GpuAccuracy::High);
        break;
    case Settings::GpuAccuracy::High:
        Settings::values.gpu_accuracy.SetValue(Settings::GpuAccuracy::Low);
        break;
    }

    QtCommon::system->ApplySettings();
    UpdateGPUAccuracyButton();
}

void MainWindow::OnMute() {
    Settings::values.audio_muted = !Settings::values.audio_muted;
    UpdateVolumeUI();
}

void MainWindow::OnDecreaseVolume() {
    Settings::values.audio_muted = false;
    const auto current_volume = static_cast<s32>(Settings::values.volume.GetValue());
    int step = 5;
    if (current_volume <= 30) {
        step = 2;
    }
    if (current_volume <= 6) {
        step = 1;
    }
    Settings::values.volume.SetValue((std::max)(current_volume - step, 0));
    UpdateVolumeUI();
}

void MainWindow::OnIncreaseVolume() {
    Settings::values.audio_muted = false;
    const auto current_volume = static_cast<s32>(Settings::values.volume.GetValue());
    int step = 5;
    if (current_volume < 30) {
        step = 2;
    }
    if (current_volume < 6) {
        step = 1;
    }
    Settings::values.volume.SetValue(current_volume + step);
    UpdateVolumeUI();
}

QWidget* MainWindow::GameSurface() const {
    if (render_window != nullptr && render_window->isVisible()) {
        return render_window;
    }
    return centralWidget();
}

void MainWindow::AddQuickGraphicsMenu(QMenu& menu) {
    // One submenu per choice, the current value ticked.
    const auto choices = [&menu](const QString& title, const auto& texts, const auto& current,
                                 auto pick) {
        QMenu* const sub = menu.addMenu(title);
        auto* const group = new QActionGroup(sub);
        for (const auto& [choice, text] : texts) {
            QAction* const action = sub->addAction(text, [pick, value = choice] { pick(value); });
            action->setCheckable(true);
            action->setChecked(choice == current);
            group->addAction(action);
        }
        return sub;
    };
    choices(tr("Upscaling Filter"), ConfigurationShared::scaling_filter_texts_map,
            Settings::values.scaling_filter.GetValue(), [this](Settings::ScalingFilter filter) {
                Settings::values.scaling_filter.SetValue(filter);
                UpdateFilterText();
            });
    choices(tr("Anti-Aliasing"), ConfigurationShared::anti_aliasing_texts_map,
            Settings::values.anti_aliasing.GetValue(), [this](Settings::AntiAliasing mode) {
                Settings::values.anti_aliasing.SetValue(mode);
                UpdateAAText();
            });
    {
        QMenu* const sub = menu.addMenu(tr("Frame Generation"));
        auto* const group = new QActionGroup(sub);
        const bool on = Settings::values.frame_gen.GetValue();
        QAction* const off = sub->addAction(tr("Off"), [this] {
            Settings::values.frame_gen.SetValue(false);
            UpdateFrameGenButton();
        });
        off->setCheckable(true);
        off->setChecked(!on);
        group->addAction(off);
        for (const auto& [choice, text] : ConfigurationShared::frame_gen_type_texts_map) {
            QAction* const action = sub->addAction(text, [this, type = choice] {
                Settings::values.frame_gen_type.SetValue(type);
                Settings::values.frame_gen.SetValue(true);
                UpdateFrameGenButton();
            });
            action->setCheckable(true);
            action->setChecked(on && Settings::FrameGenTypeInUse() == choice);
            group->addAction(action);
        }
    }
    choices(tr("Console Mode"), ConfigurationShared::use_docked_mode_texts_map,
            Settings::values.use_docked_mode.GetValue(), [this](Settings::ConsoleMode mode) {
                if (mode != Settings::values.use_docked_mode.GetValue()) {
                    OnToggleDockedMode();
                }
            });
    menu.addAction(tr("Graphics Settings..."), this, &MainWindow::OnConfigure);
}

void MainWindow::OnToggleAdaptingFilter() {
    auto filter = Settings::values.scaling_filter.GetValue();
    filter = Settings::ScalingFilter(u32(filter) + 1);
    if (u32(filter) > u32(Settings::EnumMetadata<Settings::ScalingFilter>::GetLast()))
        filter = Settings::EnumMetadata<Settings::ScalingFilter>::GetFirst();
    Settings::values.scaling_filter.SetValue(filter);
    filter_status_button->setChecked(true);
    UpdateFilterText();
}

void MainWindow::OnToggleGraphicsAPI() {
    auto api = Settings::values.renderer_backend.GetValue();
    switch (api) {
#ifdef HAS_OPENGL
    case Settings::RendererBackend::Vulkan:
        api = Settings::RendererBackend::OpenGL_GLSL;
        break;
    case Settings::RendererBackend::OpenGL_GLSL:
        api = Settings::RendererBackend::OpenGL_GLASM;
        break;
    case Settings::RendererBackend::OpenGL_GLASM:
        api = Settings::RendererBackend::OpenGL_SPIRV;
        break;
    case Settings::RendererBackend::OpenGL_SPIRV:
        api = Settings::RendererBackend::Null;
        break;
#else
    case Settings::RendererBackend::Vulkan:
        api = Settings::RendererBackend::Null;
        break;
#endif
    case Settings::RendererBackend::Null:
        api = Settings::RendererBackend::Vulkan;
        break;
    default:
        break;
    }
    Settings::values.renderer_backend.SetValue(api);
    renderer_status_button->setChecked(api == Settings::RendererBackend::Vulkan);
    UpdateAPIText();
}

void MainWindow::OnConfigurePerGame() {
    const u64 title_id = QtCommon::system->GetApplicationProcessProgramID();
    OpenPerGameConfiguration(title_id, current_game_path.toStdString());
}

void MainWindow::OpenPerGameConfiguration(u64 title_id, const std::string& file_name) {
    Settings::SetConfiguringGlobal(false);
    ConfigurePerGame dialog(this, title_id, file_name, vk_device_records, *QtCommon::system);
    dialog.LoadFromFile(Core::GetGameFileFromPath(QtCommon::vfs, file_name));

    const auto result = dialog.exec();

    if (result != QDialog::Accepted && !UISettings::values.configuration_applied) {
        Settings::RestoreGlobalState(QtCommon::system->IsPoweredOn());
        return;
    } else if (result == QDialog::Accepted) {
        dialog.ApplyConfiguration();
    }

    const auto reload = UISettings::values.is_game_list_reload_pending.exchange(false);
    if (reload) {
        OnGameListRefresh();
    }

    // Do not cause the global config to write local settings into the config file
    const bool is_powered_on = QtCommon::system->IsPoweredOn();
    Settings::RestoreGlobalState(is_powered_on);
    QtCommon::system->HIDCore().ReloadInputDevices();

    UISettings::values.configuration_applied = false;

    if (!is_powered_on) {
        config->SaveAllValues();
    }
}

void MainWindow::OnLoadAmiibo() {
    if (QtCommon::emu_thread == nullptr || !QtCommon::emu_thread->IsRunning() ||
        is_amiibo_file_select_active)
        return;

    auto* virtual_amiibo = input_subsystem->GetVirtualAmiibo();

    // Remove amiibo if one is connected
    if (virtual_amiibo->GetCurrentState() == InputCommon::VirtualAmiibo::State::TagNearby) {
        virtual_amiibo->CloseAmiibo();
        QMessageBox::warning(this, tr("Amiibo"), tr("The current amiibo has been removed"));
        return;
    }

    if (virtual_amiibo->GetCurrentState() != InputCommon::VirtualAmiibo::State::WaitingForAmiibo) {
        QMessageBox::warning(this, tr("Error"), tr("The current game is not looking for amiibos"));
        return;
    }

    is_amiibo_file_select_active = true;
    const QString extensions{QStringLiteral("*.bin")};
    const QString file_filter = tr("Amiibo File (%1);; All Files (*.*)").arg(extensions);
    const QString filename = QFileDialog::getOpenFileName(this, tr("Load Amiibo"), {}, file_filter);
    is_amiibo_file_select_active = false;

    if (filename.isEmpty()) {
        return;
    }

    LoadAmiibo(filename);
}

// TODO(crueter): does this need to be ported to QML?
bool MainWindow::question(QWidget* parent, const QString& title, const QString& text,
                          QMessageBox::StandardButtons buttons,
                          QMessageBox::StandardButton defaultButton) {
    QMessageBox* box_dialog = new QMessageBox(parent);
    box_dialog->setWindowTitle(title);
    box_dialog->setText(text);
    box_dialog->setStandardButtons(buttons);
    box_dialog->setDefaultButton(defaultButton);

    ControllerNavigation* controller_navigation =
        new ControllerNavigation(QtCommon::system->HIDCore(), box_dialog);
    connect(controller_navigation, &ControllerNavigation::TriggerKeyboardEvent,
            [box_dialog](Qt::Key key) {
                QKeyEvent* event = new QKeyEvent(QEvent::KeyPress, key, Qt::NoModifier);
                QCoreApplication::postEvent(box_dialog, event);
            });
    int res = box_dialog->exec();

    controller_navigation->UnloadController();
    return res == QMessageBox::Yes;
}

void MainWindow::LoadAmiibo(const QString& filename) {
    auto* virtual_amiibo = input_subsystem->GetVirtualAmiibo();
    const QString title = tr("Error loading Amiibo data");
    // Remove amiibo if one is connected
    if (virtual_amiibo->GetCurrentState() == InputCommon::VirtualAmiibo::State::TagNearby) {
        virtual_amiibo->CloseAmiibo();
        QMessageBox::warning(this, tr("Amiibo"), tr("The current amiibo has been removed"));
        return;
    }

    switch (virtual_amiibo->LoadAmiibo(filename.toStdString())) {
    case InputCommon::VirtualAmiibo::Info::NotAnAmiibo:
        QMessageBox::warning(this, title, tr("The selected file is not a valid amiibo"));
        break;
    case InputCommon::VirtualAmiibo::Info::UnableToLoad:
        QMessageBox::warning(this, title, tr("The selected file is already on use"));
        break;
    case InputCommon::VirtualAmiibo::Info::WrongDeviceState:
        QMessageBox::warning(this, title, tr("The current game is not looking for amiibos"));
        break;
    case InputCommon::VirtualAmiibo::Info::Unknown:
        QMessageBox::warning(this, title, tr("An unknown error occurred"));
        break;
    default:
        break;
    }
}

void MainWindow::OnOpenRootDataFolder() {
    QtCommon::Game::OpenRootDataFolder();
}

void MainWindow::OnOpenNANDFolder() {
    QtCommon::Game::OpenNANDFolder();
}

void MainWindow::OnOpenSDMCFolder() {
    QtCommon::Game::OpenSDMCFolder();
}

void MainWindow::OnOpenModFolder() {
    QtCommon::Game::OpenModFolder();
}

void MainWindow::OnOpenLogFolder() {
    QtCommon::Game::OpenLogFolder();
}

void MainWindow::OnVerifyInstalledContents() {
    QtCommon::Content::VerifyInstalledContents();
}

void MainWindow::OnInstallFirmware() {
    QtCommon::Content::InstallFirmware();
    OnCheckFirmwareDecryption();
}

void MainWindow::OnInstallFirmwareFromZIP() {
    QtCommon::Content::InstallFirmwareZip();
    OnCheckFirmwareDecryption();
}

// TODO(crueter): QtCommon this: game list populate can be a signal?
void MainWindow::OnInstallDecryptionKeys() {
    // Don't do this while emulation is running.
    if (QtCommon::emu_thread != nullptr && QtCommon::emu_thread->IsRunning())
        return;

    QtCommon::Content::InstallKeys();

    game_list->PopulateAsync(UISettings::values.game_dirs);
    OnCheckFirmwareDecryption();
}

void MainWindow::OnAbout() {
    AboutDialog aboutDialog(this);
    aboutDialog.exec();
}

void MainWindow::OnEdenDependencies() {
    DepsDialog depsDialog(this);
    depsDialog.exec();
}

Settings::HostProfile MainWindow::RecommendedHost(QString& host_text) {
    // The PC the settings are chosen for: the GPU picked in Graphics (the first one before any
    // was), its video memory, and the RAM.
    Settings::HostProfile host;
    host.ram_bytes = Common::GetMemInfo().TotalPhysicalMemory;
#ifdef _WIN32
    host.windows = true;
#else
    host.windows = false;
#endif
    QString gpu_name = tr("Unknown graphics card");
    if (vk_device_records.empty()) {
        VkDeviceInfo::PopulateRecords(vk_device_records, this->window()->windowHandle());
    }
    if (!vk_device_records.empty()) {
        const size_t index = (std::min)(
            static_cast<size_t>(Settings::values.vulkan_device.GetValue(true)),
            vk_device_records.size() - 1);
        const auto& record = vk_device_records[index];
        host.amd = record.vendor_id == 0x1002;
        host.integrated = record.integrated;
        host.vram_bytes = record.vram_bytes;
        gpu_name = QString::fromStdString(record.name);
    }
    host_text =
        tr("%1, %2 GB of video memory, %3 GB of RAM.")
            .arg(gpu_name)
            .arg(static_cast<double>(host.vram_bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 0)
            .arg(static_cast<double>(host.ram_bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 0);
    LOG_INFO(Config,
             "Recommended settings for: {} (AMD {}, integrated {}), {} MiB of video memory, {} "
             "MiB of RAM",
             gpu_name.toStdString(), host.amd, host.integrated, host.vram_bytes >> 20,
             host.ram_bytes >> 20);
    return host;
}

void MainWindow::OfferRecommendedSettings() {
    // CHEEZYEMU_RECOMMENDED_DRYRUN=1: log what the recommended settings would change on this
    // PC and put everything back (to check the table without clicking through the dialogs).
    if (qEnvironmentVariableIsSet("CHEEZYEMU_RECOMMENDED_DRYRUN")) {
        static bool done = false;
        if (!std::exchange(done, true)) {
            QString text;
            const Settings::HostProfile host = RecommendedHost(text);
            const std::string backup = Settings::values.recommended_settings_backup.GetValue();
            Settings::values.recommended_settings_backup = std::string{};
            const auto changes = Settings::ApplyRecommendedSettings(Settings::values, host);
            for (const auto& change : changes) {
                LOG_INFO(Config, "Recommended (dry run): {} {} -> {}", change.setting->GetLabel(),
                         change.previous, change.current);
            }
            Settings::RestorePreviousSettings(Settings::values);
            Settings::values.recommended_settings_backup = backup;
            LOG_INFO(Config, "Recommended (dry run): {} settings would change", changes.size());
        }
        return;
    }
    if (emulation_running || boot_in_progress || close_pending ||
        Settings::values.recommended_settings_prompt_shown.GetValue()) {
        return;
    }

    // First-launch Language Selector (sets both Emulator UI & System/In-Game Language for OoT)
    {
        struct LangChoice {
            const char* label;
            const char* ui_code;
            Settings::Language sys_lang;
        };
        static constexpr std::array<LangChoice, 10> kLangChoices{{
            {"Português do Brasil", "pt_BR", Settings::Language::PortugueseBrazilian},
            {"English (American)", "en", Settings::Language::EnglishAmerican},
            {"Español (Latinoamérica)", "es", Settings::Language::SpanishLatin},
            {"Español (España)", "es", Settings::Language::Spanish},
            {"Français", "fr", Settings::Language::French},
            {"Deutsch", "de", Settings::Language::German},
            {"Italiano", "it", Settings::Language::Italian},
            {"日本語 (Japanese)", "ja", Settings::Language::Japanese},
            {"한국어 (Korean)", "ko", Settings::Language::Korean},
            {"中文 (简体)", "zh_CN", Settings::Language::ChineseSimplified},
        }};

        QDialog lang_dlg(this);
        lang_dlg.setWindowTitle(tr("Language / Idioma"));
        lang_dlg.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
        lang_dlg.setMinimumWidth(420);
        auto* v = new QVBoxLayout(&lang_dlg);
        auto* msg = new QLabel(
            tr("Choose the language for FritCheeLii and The Legend of Zelda: Ocarina of Time.\n"
               "This sets both the emulator menus and the in-game language:"),
            &lang_dlg);
        msg->setWordWrap(true);
        v->addWidget(msg);

        auto* combo = new QComboBox(&lang_dlg);
        const QString sys_locale = QLocale::system().name();
        int default_idx = 1; // English (American)
        for (size_t i = 0; i < kLangChoices.size(); ++i) {
            combo->addItem(QString::fromUtf8(kLangChoices[i].label), static_cast<int>(i));
            const QString ui_c = QString::fromLatin1(kLangChoices[i].ui_code);
            if (sys_locale.compare(ui_c, Qt::CaseInsensitive) == 0 ||
                (default_idx == 1 && sys_locale.startsWith(ui_c.left(2), Qt::CaseInsensitive))) {
                default_idx = static_cast<int>(i);
            }
        }
        combo->setCurrentIndex(default_idx);
        v->addWidget(combo);

        auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok, &lang_dlg);
        connect(btns, &QDialogButtonBox::accepted, &lang_dlg, &QDialog::accept);
        v->addWidget(btns);

        if (lang_dlg.exec() == QDialog::Accepted) {
            const auto& chosen = kLangChoices[static_cast<size_t>(combo->currentData().toInt())];
            Settings::values.language_index.SetValue(chosen.sys_lang);
            OnLanguageChanged(QString::fromLatin1(chosen.ui_code));
            OnSaveConfig();
        }
    }

    OnApplyRecommendedSettings();
}

void MainWindow::OnApplyRecommendedSettings() {
    if (emulation_running) {
        return;
    }
    QString host_text;
    const Settings::HostProfile host = RecommendedHost(host_text);
    const auto choice = RecommendedSettingsDialog::ChoosePreset(this, host_text);
    if (emulation_running) {
        // A game started behind the question; ask again when none runs.
        return;
    }
    Settings::values.recommended_settings_prompt_shown = true;
    if (choice == RecommendedSettingsDialog::PresetChoice::Cancel) {
        OnSaveConfig();
        return;
    }
    Settings::HostProfile chosen = host;
    constexpr u64 GiB = u64{1} << 30;
    if (choice == RecommendedSettingsDialog::PresetChoice::Entry4GB) {
        chosen.ram_bytes = 16 * GiB;
        chosen.vram_bytes = 4 * GiB;
        chosen.integrated = false;
    } else if (choice == RecommendedSettingsDialog::PresetChoice::Mid8GB) {
        chosen.ram_bytes = 16 * GiB;
        chosen.vram_bytes = 8 * GiB;
        chosen.integrated = false;
    } else if (choice == RecommendedSettingsDialog::PresetChoice::High16GB) {
        chosen.ram_bytes = 32 * GiB;
        chosen.vram_bytes = 16 * GiB;
        chosen.integrated = false;
    }
    const auto changes = Settings::ApplyRecommendedSettings(Settings::values, chosen);
    const bool entry_4gb = chosen.integrated || chosen.vram_bytes < 7 * GiB;
    Settings::values.test_4k_mip_cap.SetValue(entry_4gb);
    Settings::values.test_vram_gc_4gb.SetValue(entry_4gb);
    Settings::values.test_tex_tidy_1s.SetValue(entry_4gb);
    Settings::values.test_shadow_size_steps.SetValue(true);
    Settings::values.test_poll_backoff.SetValue(true);
    Settings::values.test_changebank_hold.SetValue(true);
    Settings::values.test_occlusion_off.SetValue(true);
    Settings::values.test_jit_block_warmup.SetValue(true);
    Settings::values.test_host_zstd.SetValue(true);
    Settings::values.test_fast_astc_decoder.SetValue(true);
    Settings::values.test_exact_byte_readback.SetValue(true);
    Settings::values.test_precache_crash_skip.SetValue(true);
    LOG_INFO(Config, "Applied the recommended settings: {} changed", changes.size());
    Settings::UpdateGPUAccuracy();
    OnSaveConfig();
    UpdateStatusButtons();
    RecommendedSettingsDialog::ShowApplied(this, changes);
}

void MainWindow::OnRestorePreviousSettings() {
    if (emulation_running) {
        return;
    }
    const auto answer = QMessageBox::question(
        this, tr("Restore Default Settings"),
        tr("Restore FritCheeLii's optimized default settings?\n\n"
           "This resets graphics & performance options to the default entry-friendly profile "
           "(Handheld, 1X, Performance 50% FSR, AA Off, No sharpening, Low GPU accuracy, "
           "Conservative VRAM, BC3 ASTC, Async Shaders) with all 12 verified performance "
           "switches ON."),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }
    constexpr u64 GiB = u64{1} << 30;
    const Settings::HostProfile default_profile{
        .ram_bytes = 16 * GiB,
        .vram_bytes = 4 * GiB,
        .amd = false,
        .integrated = false,
        .windows = true,
    };
    const auto changes = Settings::ApplyRecommendedSettings(Settings::values, default_profile);
    Settings::values.use_docked_mode.SetValue(Settings::ConsoleMode::Handheld);
    Settings::values.oot_30fps.SetValue(false);
    Settings::values.test_4k_mip_cap.SetValue(true);
    Settings::values.test_shadow_size_steps.SetValue(true);
    Settings::values.test_poll_backoff.SetValue(true);
    Settings::values.test_changebank_hold.SetValue(true);
    Settings::values.test_occlusion_off.SetValue(true);
    Settings::values.test_tex_tidy_1s.SetValue(true);
    Settings::values.test_jit_block_warmup.SetValue(true);
    Settings::values.test_host_zstd.SetValue(true);
    Settings::values.test_vram_gc_4gb.SetValue(true);
    Settings::values.test_fast_astc_decoder.SetValue(true);
    Settings::values.test_exact_byte_readback.SetValue(true);
    Settings::values.test_precache_crash_skip.SetValue(true);
    LOG_INFO(Config, "Restored FritCheeLii default settings: {} changed", changes.size());
    Settings::UpdateGPUAccuracy();
    OnSaveConfig();
    UpdateStatusButtons();
    RecommendedSettingsDialog::ShowRestored(this, changes);
}

void MainWindow::OnDataDialog() {
    DataDialog dataDialog(this);
    dataDialog.exec();

    // refresh stuff in case it was cleared
    OnGameListRefresh();
}

void MainWindow::OnToggleFilterBar() {
    game_list->SetFilterVisible(ui->action_Show_Filter_Bar->isChecked());
    if (ui->action_Show_Filter_Bar->isChecked())
        game_list->SetFilterFocus();
    else
        game_list->ClearFilter();
}

void MainWindow::OnToggleStatusBar() {
    statusBar()->setVisible(ui->action_Show_Status_Bar->isChecked());
}

void MainWindow::OnTogglePerfOverlay() {
    if (perf_overlay)
        perf_overlay->setVisible(ui->action_Show_Performance_Overlay->isChecked());
}

#ifdef HAS_RESHADE
void MainWindow::OnPostProcessingShaders() {
    if (post_processing_dialog == nullptr) {
        post_processing_dialog = new ConfigurePostProcessing(this);
        connect(post_processing_dialog, &QDialog::finished, post_processing_dialog, [this]() {
            post_processing_dialog->deleteLater();
            post_processing_dialog = nullptr;
            UpdatePostShaderText();
        });
    }

    post_processing_dialog->show();
    post_processing_dialog->raise();
    post_processing_dialog->activateWindow();
}
#endif

void MainWindow::OnGameListRefresh() {
    // Resets metadata cache and reloads
    QtCommon::Game::ResetMetadata(false);
    game_list->RefreshGameDirectory();
    game_list->RefreshExternalContent();
    SetFirmwareVersion();
}

#ifdef LICHII_NX_TOOLS
void MainWindow::OnGameListEditNxMetadata(const std::string& game_path) {
    const auto can_edit = [this] {
        if (boot_in_progress || close_pending || nx_metadata_write_in_progress) {
            return false;
        }
        if (emulation_running || QtCommon::system->IsPoweredOn()) {
            QMessageBox::information(this, tr("NX Archive"),
                                     tr("Stop emulation before editing NX metadata."));
            return false;
        }
        return true;
    };
    if (!can_edit()) {
        return;
    }
    nx_tools->EditNxMetadata(game_path, [this, &can_edit] {
        if (!can_edit()) {
            return false;
        }
        nx_metadata_write_in_progress = true;
        game_list->SetScanEnabled(false);
        // The manual provider keeps NX sessions alive through registered updates and DLC.
        QtCommon::provider->ClearAllEntries();
        return true;
    });
}

void MainWindow::OnGameListNxTool(const std::string& game_path,
                                  void (NxTools::*tool)(const std::string&)) {
    // An archive edited in place must not be read by a running game.
    if (emulation_running && tool != &NxTools::ConvertToNx &&
        current_game_path == QString::fromStdString(game_path)) {
        QMessageBox::information(this, tr("NX Archive"),
                                 tr("Stop the game before changing its NX archive."));
        return;
    }
    (nx_tools->*tool)(game_path);
}
#endif

void MainWindow::OnGameListConvertToNup(const std::string& game_path) {
    if (nup_running)
        return;

    const auto root = FileSys::Nup::DumpRootFromMain(game_path);
    if (!root)
        return;
    const QString convert_title = tr("Convert to NUP");
    const auto archive = FileSys::Nup::DefaultArchivePath(*root);
    if (std::filesystem::exists(archive)) {
        QMessageBox::information(this, convert_title,
                                 tr("The target archive already exists:\n%1")
                                     .arg(QString::fromStdString(Common::FS::PathToUTF8String(archive))));
        return;
    }

    const bool resume = FileSys::Nup::HasResumableJournal(archive);
    bool delete_sources = resume;
    FileSys::Nup::Metadata metadata;
    QString progress_title;
    QPixmap progress_icon;
    if (resume) {
        if (QMessageBox::question(this, tr("Resume Conversion"),
                                  tr("Resume the interrupted conversion?"),
                                  QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
            return;
    } else {
        u64 needed{};
        {
            std::error_code ec;
            for (std::filesystem::recursive_directory_iterator it(*root, ec), end;
                 !ec && it != end; it.increment(ec)) {
                if (it->is_regular_file(ec))
                    needed += it->file_size(ec);
            }
        }
        std::error_code space_error;
        const auto space = std::filesystem::space(archive.parent_path(), space_error);
        NupMetadataDialog dialog(*root, archive, needed, space_error ? 0 : space.available, this);
        if (dialog.exec() != QDialog::Accepted)
            return;
        delete_sources = dialog.DeleteSources();
        metadata = dialog.Metadata();
        progress_title = dialog.DisplayName();
        progress_icon = dialog.CurrentIcon();
    }

    nup_running = true;
    nup_source_path = game_path;
    game_list->SetNupConversionRunning(true);
    nup_cancel = std::make_shared<std::atomic_bool>(false);
    nup_progress = new NupProgressDialog(tr("Converting to NUP"), progress_title, progress_icon, this);
    connect(nup_progress, &NupProgressDialog::CancelRequested, this,
            [this, cancel = nup_cancel] {
                cancel->store(true);
                if (nup_progress)
                    nup_progress->SetCancelling();
            });
    nup_progress->show();

    const auto cancel = nup_cancel;
    auto last_update = std::make_shared<std::chrono::steady_clock::time_point>();
    nup_watcher.setFuture(QtConcurrent::run([this, root = *root, archive, delete_sources, metadata,
                                                  cancel, last_update] {
        std::string error;
        const auto on_progress = [this, last_update](
                                     const FileSys::Nup::PackProgress& progress) {
                const auto now = std::chrono::steady_clock::now();
                if (now - *last_update < std::chrono::milliseconds(200))
                    return;
                *last_update = now;
                QMetaObject::invokeMethod(
                    this,
                    [this, progress] {
                        if (!nup_progress)
                            return;
                        nup_progress->SetProgress(progress);
                    },
                    Qt::QueuedConnection);
        };
        const auto result = FileSys::Nup::PackDump(
            root, archive, {.delete_sources = delete_sources, .metadata = metadata}, on_progress,
            cancel.get(), &error);
        QMetaObject::invokeMethod(
            this,
            [this, result, delete_sources, error] {
                nup_running = false;
                nup_source_path.clear();
                game_list->SetNupConversionRunning(false);
                if (nup_progress) {
                    nup_progress->Finish();
                    nup_progress->deleteLater();
                    nup_progress = nullptr;
                }
                nup_cancel.reset();
                switch (result) {
                case FileSys::Nup::PackResult::Success:
                    QMessageBox::information(
                        this, tr("Conversion Complete"),
                        delete_sources ? tr("The NUP was created and the loose folder was "
                                            "removed.")
                                       : tr("The NUP was created. You can delete the loose "
                                            "folder if you no longer need it."));
                    OnGameListRefresh();
                    break;
                case FileSys::Nup::PackResult::Cancelled:
                    if (delete_sources)
                        QMessageBox::information(this, tr("Conversion Cancelled"),
                                                 tr("The conversion can be resumed by choosing "
                                                    "Convert to NUP again."));
                    break;
                case FileSys::Nup::PackResult::InvalidSource:
                case FileSys::Nup::PackResult::IoError:
                    QMessageBox::critical(this, tr("Conversion Failed"),
                                          QString::fromStdString(error));
                    break;
                }
            },
            Qt::QueuedConnection);
        return result;
    }));
}

namespace {
/// The game's title as its loader reports it, else the file name without extension.
QString GameTitleName(const std::string& game_path) {
    if (const auto loader = Loader::GetLoader(
            *QtCommon::system, QtCommon::vfs->OpenFile(game_path, FileSys::OpenMode::Read))) {
        std::string title;
        if (loader->ReadTitle(title) == Loader::ResultStatus::Success) {
            return QString::fromStdString(title);
        }
    }
    return QFileInfo(QString::fromStdString(game_path)).completeBaseName();
}
} // namespace

/// Opens the shader precache dialog for the game and starts the build, or brings a running one to
/// the front. Refused while a game runs or while this game is being converted.
void MainWindow::OnGameListPrepareShaderWarm(u64 program_id, const std::string& game_path) {
    if (shader_warm_dialog) {
        if (shader_warm_dialog->IsRunning()) {
            shader_warm_dialog->raise();
            shader_warm_dialog->activateWindow();
            return;
        }
        shader_warm_dialog->close();
    }
    if (QtCommon::emu_thread != nullptr) {
        QMessageBox::information(this, tr("Precache Shaders"),
                                 tr("Close the running game first."));
        return;
    }
    if (nup_running && game_path == nup_source_path) {
        QMessageBox::information(this, tr("Precache Shaders"),
                                 tr("This game is being converted. Try again when it is done."));
        return;
    }

    const auto path = std::filesystem::path{std::u8string{game_path.begin(), game_path.end()}};
    shader_warm_dialog =
        new ShaderWarmDialog(*QtCommon::system, path, program_id, GameTitleName(game_path), this);
    connect(shader_warm_dialog, &QDialog::finished, shader_warm_dialog, &QObject::deleteLater);
    shader_warm_dialog->show();
    shader_warm_dialog->Start();
}

/// With precache_shaders on: a title precached before is precached again only when the driver or
/// its precache file changed (the renderer checks). For one never precached, Ask asks whether to
/// precache before the game starts, and a title without a precache file gets one built from its
/// game files first. A stopped or failed build starts the game without precaching.
void MainWindow::PrepareShaderPrecache(u64 title_id, const std::filesystem::path& game_path) {
    namespace ShaderWarm = VideoCommon::ShaderWarm;
    ShaderWarm::RequestWarmBeforeStart(false);
    const auto mode = Settings::values.precache_shaders.GetValue();
    // The precache runs where the disk shader cache loads.
    if (title_id == 0 || mode == Settings::PrecacheShaders::Off ||
        !Settings::values.use_disk_shader_cache.GetValue()) {
        return;
    }
    if (!ShaderWarm::WarmPending(title_id)) {
        // Precached before: the renderer runs it again only when the driver or the file changed.
        ShaderWarm::RequestWarmBeforeStart(true);
        return;
    }
    if (mode == Settings::PrecacheShaders::Ask) {
        QMessageBox box(QMessageBox::Question, tr("Precache Shaders"),
                        tr("The shaders of this game are not precached yet. Precache them now?\n\n"
                           "The game starts when they are done. The first time, the game files "
                           "are read and their shaders are built on every CPU thread, with the "
                           "shaders earlier play sessions saved, which takes a few minutes. Later "
                           "launches only build what is new, until the GPU driver changes. The "
                           "loading screen has a Skip button.\n\n"
                           "You can change this in Configure, Graphics, Advanced."),
                        QMessageBox::NoButton, this);
        QPushButton* const precache = box.addButton(tr("Precache now"), QMessageBox::AcceptRole);
        box.addButton(tr("Start without"), QMessageBox::RejectRole);
        box.setDefaultButton(precache);
        box.exec();
        const bool now = box.clickedButton() == precache;
        LOG_INFO(Frontend, "Shader precache before the game starts: {}", now ? "yes" : "no");
        if (!now) {
            return;
        }
    }
    std::error_code ec;
    if (!std::filesystem::exists(ShaderWarm::ComputeWarmPath(title_id), ec)) {
        ShaderWarmDialog dialog(*QtCommon::system, game_path, title_id,
                                GameTitleName(Common::FS::PathToUTF8String(game_path)), this);
        connect(&dialog, &ShaderWarmDialog::BuildFinished, &dialog, [&dialog](bool ok) {
            if (ok) {
                dialog.accept();
            }
        });
        dialog.Start();
        dialog.exec();
        if (!std::filesystem::exists(ShaderWarm::ComputeWarmPath(title_id), ec)) {
            return;
        }
    }
    ShaderWarm::RequestWarmBeforeStart(true);
}

/// Deletes the game's precache files after a confirmation, showing the error when it fails.
void MainWindow::OnGameListDeleteShaderWarm(u64 program_id) {
    if (shader_warm_dialog && shader_warm_dialog->IsRunning() &&
        shader_warm_dialog->TitleId() == program_id) {
        // The builder writes this title's files: deleting them under it would lose the result or
        // fail it. Other titles' files are in their own folders.
        QMessageBox::information(this, tr("Delete Shader Precache"),
                                 tr("Shaders are being precached. Try again when it is done."));
        shader_warm_dialog->raise();
        shader_warm_dialog->activateWindow();
        return;
    }
    if (QMessageBox::question(this, tr("Delete Shader Precache"),
                              tr("Delete the shader precache files of this game? They are built "
                                 "again the next time the game is precached."),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    std::string error;
    if (!DeleteShaderWarmFiles(program_id, error)) {
        QMessageBox::critical(this, tr("Delete Shader Precache"),
                              tr("The files could not be deleted: %1")
                                  .arg(QString::fromStdString(error)));
    }
}

void MainWindow::OnGameListExtractNup(const std::string& game_path) {
    if (nup_running) {
        return;
    }
    const auto to_path = [](const std::string& utf8) {
        return std::filesystem::path{std::u8string{utf8.begin(), utf8.end()}};
    };
    const auto archive = to_path(game_path);
    const auto out_dir = QFileDialog::getSaveFileName(
        this, tr("Extract NUP"),
        QString::fromStdString(Common::FS::PathToUTF8String(
            FileSys::Nup::DefaultExtractPath(archive))));
    if (out_dir.isEmpty()) {
        return;
    }
    const auto out_path = to_path(out_dir.toStdString());
    if (std::filesystem::exists(out_path)) {
        QMessageBox::information(this, tr("Extract NUP"),
                                 tr("The target directory already exists:\n%1").arg(out_dir));
        return;
    }
    const auto probed = FileSys::Nup::ProbeNupMetadata(archive);
    const QString progress_title =
        QString::fromStdString(probed.title_name).trimmed().isEmpty()
            ? tr("Extracting NUP")
            : QString::fromStdString(probed.title_name);
    QPixmap progress_icon;
    if (!probed.icon.empty()) {
        progress_icon.loadFromData(probed.icon.data(),
                                   static_cast<uint>(probed.icon.size()));
    }

    nup_running = true;
    nup_source_path = game_path;
    game_list->SetNupConversionRunning(true);
    nup_cancel = std::make_shared<std::atomic_bool>(false);
    nup_progress = new NupProgressDialog(tr("Extracting NUP"), progress_title, progress_icon, this);
    connect(nup_progress, &NupProgressDialog::CancelRequested, this,
            [this, cancel = nup_cancel] {
                cancel->store(true);
                if (nup_progress) {
                    nup_progress->SetCancelling();
                }
            });
    nup_progress->show();

    const auto cancel = nup_cancel;
    auto last_update = std::make_shared<std::chrono::steady_clock::time_point>();
    nup_watcher.setFuture(QtConcurrent::run([this, archive, out_path, cancel, last_update] {
        std::string error;
        const auto on_progress = [this,
                                  last_update](const FileSys::Nup::PackProgress& progress) {
            const auto now = std::chrono::steady_clock::now();
            if (now - *last_update < std::chrono::milliseconds(200)) {
                return;
            }
            *last_update = now;
            QMetaObject::invokeMethod(
                this,
                [this, progress] {
                    if (!nup_progress) {
                        return;
                    }
                    nup_progress->SetProgress(progress);
                },
                Qt::QueuedConnection);
        };
        const auto result =
            FileSys::Nup::ExtractNup(archive, out_path, on_progress, cancel.get(), &error);
        QMetaObject::invokeMethod(
            this,
            [this, result, error, out_path] {
                nup_running = false;
                nup_source_path.clear();
                game_list->SetNupConversionRunning(false);
                if (nup_progress) {
                    nup_progress->Finish();
                    nup_progress->deleteLater();
                    nup_progress = nullptr;
                }
                nup_cancel.reset();
                switch (result) {
                case FileSys::Nup::ExtractResult::Success:
                    QMessageBox::information(
                        this, tr("Extraction Complete"),
                        tr("The NUP was extracted. You can delete the NUP file if you no longer "
                           "need it."));
                    // Only a new loose dump can appear, so one rescan is enough. The full refresh
                    // also rescans external content and the firmware on the UI thread.
                    game_list->RefreshGameDirectory();
                    break;
                case FileSys::Nup::ExtractResult::Cancelled:
                    break;
                case FileSys::Nup::ExtractResult::InvalidSource:
                case FileSys::Nup::ExtractResult::IoError:
                    QMessageBox::critical(this, tr("Extraction Failed"),
                                          QString::fromStdString(error));
                    break;
                }
            },
            Qt::QueuedConnection);
        return FileSys::Nup::PackResult::Success;
    }));
}

void MainWindow::OnGameListEditNupMetadata(const std::string& game_path) {
    if (nup_running) {
        return;
    }
    const auto to_path = [](const std::string& utf8) {
        return std::filesystem::path{std::u8string{utf8.begin(), utf8.end()}};
    };
    const auto archive = to_path(game_path);
    NupEditDialog dialog(archive, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto edit = dialog.Edit();
    if (!edit.title_name && !edit.icon && !edit.display_version && !edit.publisher &&
        !edit.localized_titles) {
        return;
    }
    const QString progress_title = dialog.DisplayName();
    const QPixmap progress_icon = dialog.CurrentIcon();

    nup_running = true;
    nup_source_path = game_path;
    game_list->SetNupConversionRunning(true);
    nup_cancel = std::make_shared<std::atomic_bool>(false);
    nup_progress = new NupProgressDialog(tr("Editing NUP Metadata"), progress_title, progress_icon,
                                         this);
    connect(nup_progress, &NupProgressDialog::CancelRequested, this,
            [this, cancel = nup_cancel] {
                cancel->store(true);
                if (nup_progress) {
                    nup_progress->SetCancelling();
                }
            });
    nup_progress->show();

    const auto cancel = nup_cancel;
    auto last_update = std::make_shared<std::chrono::steady_clock::time_point>();
    nup_watcher.setFuture(QtConcurrent::run([this, archive, edit, cancel, last_update] {
        std::string error;
        const auto on_progress = [this,
                                  last_update](const FileSys::Nup::PackProgress& progress) {
            const auto now = std::chrono::steady_clock::now();
            if (now - *last_update < std::chrono::milliseconds(200)) {
                return;
            }
            *last_update = now;
            QMetaObject::invokeMethod(
                this,
                [this, progress] {
                    if (!nup_progress) {
                        return;
                    }
                    nup_progress->SetProgress(progress);
                },
                Qt::QueuedConnection);
        };
        const auto result =
            FileSys::Nup::EditNupMetadata(archive, edit, &error, cancel.get(), on_progress);
        QMetaObject::invokeMethod(
            this,
            [this, result, error] {
                nup_running = false;
                nup_source_path.clear();
                game_list->SetNupConversionRunning(false);
                if (nup_progress) {
                    nup_progress->Finish();
                    nup_progress->deleteLater();
                    nup_progress = nullptr;
                }
                nup_cancel.reset();
                switch (result) {
                case FileSys::Nup::EditResult::Success:
                    QMessageBox::information(this, tr("Edit Complete"),
                                             tr("The NUP metadata was updated."));
                    // The cached name and icon are keyed by title, so they must go; the rest is
                    // one rescan instead of the full refresh.
                    QtCommon::Game::ResetMetadata(false);
                    game_list->RefreshGameDirectory();
                    break;
                case FileSys::Nup::EditResult::NoChange:
                case FileSys::Nup::EditResult::Cancelled:
                    break;
                case FileSys::Nup::EditResult::InvalidSource:
                case FileSys::Nup::EditResult::IoError:
                    QMessageBox::critical(this, tr("Edit Failed"),
                                          QString::fromStdString(error));
                    break;
                }
            },
            Qt::QueuedConnection);
        return FileSys::Nup::PackResult::Success;
    }));
}

void MainWindow::LaunchFirmwareApplet(u64 raw_program_id,
                                      std::optional<Service::NFP::CabinetMode> cabinet_mode) {
    auto const program_id = Service::AM::AppletProgramId(raw_program_id);
    auto result = FirmwareManager::VerifyFirmware(*QtCommon::system.get());
    using namespace QtCommon::StringLookup;
    switch (result) {
    case FirmwareManager::ErrorFirmwareMissing:
        QMessageBox::warning(this, tr("No firmware available"),
                             Lookup(FwCheckErrorFirmwareMissing));
        return;
    case FirmwareManager::ErrorFirmwareCorrupted:
        QMessageBox::warning(this, tr("Firmware Corrupted"), Lookup(FwCheckErrorFirmwareCorrupted));
        return;
    default:
        break;
    }
    auto bis_system = QtCommon::system->GetFileSystemController().GetSystemNANDContents();
    if (auto applet_nca =
            bis_system->GetEntry(u64(program_id), FileSys::ContentRecordType::Program);
        applet_nca) {
        if (auto const applet_id =
                [program_id] {
                    using namespace Service::AM;
                    switch (program_id) {
                    case AppletProgramId::OverlayDisplay:
                        return AppletId::OverlayDisplay;
                    case AppletProgramId::QLaunch:
                        return AppletId::QLaunch;
                    case AppletProgramId::Starter:
                        return AppletId::Starter;
                    case AppletProgramId::Auth:
                        return AppletId::Auth;
                    case AppletProgramId::Cabinet:
                        return AppletId::Cabinet;
                    case AppletProgramId::Controller:
                        return AppletId::Controller;
                    case AppletProgramId::DataErase:
                        return AppletId::DataErase;
                    case AppletProgramId::Error:
                        return AppletId::Error;
                    case AppletProgramId::NetConnect:
                        return AppletId::NetConnect;
                    case AppletProgramId::ProfileSelect:
                        return AppletId::ProfileSelect;
                    case AppletProgramId::SoftwareKeyboard:
                        return AppletId::SoftwareKeyboard;
                    case AppletProgramId::MiiEdit:
                        return AppletId::MiiEdit;
                    case AppletProgramId::Web:
                        return AppletId::Web;
                    case AppletProgramId::Shop:
                        return AppletId::Shop;
                    case AppletProgramId::PhotoViewer:
                        return AppletId::PhotoViewer;
                    case AppletProgramId::Settings:
                        return AppletId::Settings;
                    case AppletProgramId::OfflineWeb:
                        return AppletId::OfflineWeb;
                    case AppletProgramId::LoginShare:
                        return AppletId::LoginShare;
                    case AppletProgramId::WebAuth:
                        return AppletId::WebAuth;
                    case AppletProgramId::MyPage:
                        return AppletId::MyPage;
                    default:
                        return AppletId::None;
                    }
                }();
            applet_id != Service::AM::AppletId::None) {
            QtCommon::system->GetFrontendAppletHolder().SetCurrentAppletId(applet_id);
            if (cabinet_mode)
                QtCommon::system->GetFrontendAppletHolder().SetCabinetMode(*cabinet_mode);
            // ?
            auto const filename = QString::fromStdString((applet_nca->GetFullPath()));
            UISettings::values.roms_path = QFileInfo(filename).path().toStdString();
            BootGame(filename, LibraryAppletParameters(u64(program_id), applet_id));
        } else {
            QMessageBox::warning(this, tr("Unknown applet"),
                                 tr("Applet doesn't map to a known value."));
        }
    } else {
        QMessageBox::warning(this, tr("Record not found"),
                             tr("Applet not found. Please reinstall firmware."));
    }
}

void MainWindow::OnCreateHomeMenuDesktopShortcut() {
    QtCommon::Game::CreateHomeMenuShortcut(QtCommon::Game::ShortcutTarget::Desktop);
}

void MainWindow::OnCreateHomeMenuApplicationMenuShortcut() {
    QtCommon::Game::CreateHomeMenuShortcut(QtCommon::Game::ShortcutTarget::Applications);
}

void MainWindow::OnCaptureGlitch() {
    if (QtCommon::emu_thread == nullptr || !QtCommon::emu_thread->IsRunning()) {
        statusBar()->showMessage(tr("Capture Glitch works while a game is running."), 6000);
        return;
    }
    const QString when =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_hh-mm-ss"));
    const std::filesystem::path folder = Common::FS::GetEdenPath(Common::FS::EdenPath::LogDir) /
                                         "glitch" / when.toStdString();
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (ec) {
        statusBar()->showMessage(tr("Could not make the glitch folder."), 6000);
        return;
    }
    // A full dump of the next frame (every draw's targets), and with AMD frame generation what
    // it was given and what it made. Ids far above the debug server's own.
    static u64 next_id = u64{1} << 40;
    VideoCore::Nx2Debug::RequestCapture(
        {.id = next_id++, .directory = folder / "frame", .sampled = false, .buffers = false});
    VideoCore::Nx2Debug::RequestFrameGenCapture(folder / "framegen");
    render_window->CaptureScreenshot(
        QString::fromStdString(Common::FS::PathToUTF8String(folder / "screen.png")));
    // What was set and shown at the time.
    {
        std::ofstream info{folder / "info.txt"};
        info << "FritCheeLii " << Common::g_build_fullname << '\n'
             << "Title " << fmt::format("{:016X}", QtCommon::system->GetApplicationProcessProgramID())
             << '\n'
             << game_fps_label->text().toStdString() << " | "
             << emu_frametime_label->text().toStdString() << '\n'
             << "Upscaling: " << upscale_status_button->text().toStdString() << '\n'
             << "Frame generation: " << frame_gen_status_button->text().toStdString() << '\n'
             << "frame_gen=" << Settings::values.frame_gen.GetValue()
             << " frame_gen_type=" << static_cast<int>(Settings::values.frame_gen_type.GetValue())
             << " frame_pacing_mode="
             << static_cast<int>(Settings::values.frame_pacing_mode.GetValue())
             << " use_vsync=" << static_cast<int>(Settings::values.vsync_mode.GetValue())
             << " resolution_setup="
             << static_cast<int>(Settings::values.resolution_setup.GetValue())
             << " docked=" << Settings::IsDockedMode() << '\n';
    }
    LOG_INFO(Frontend, "Capture Glitch: {}", Common::FS::PathToUTF8String(folder));
    statusBar()->showMessage(
        tr("Glitch captured (takes a few seconds to finish writing): %1")
            .arg(QString::fromStdString(Common::FS::PathToUTF8String(folder))),
        12000);
}

void MainWindow::OnCaptureScreenshot() {
    if (QtCommon::emu_thread == nullptr || !QtCommon::emu_thread->IsRunning())
        return;

    const u64 title_id = QtCommon::system->GetApplicationProcessProgramID();
    const auto screenshot_path =
        QString::fromStdString(Common::FS::GetEdenPathString(Common::FS::EdenPath::ScreenshotsDir));
    const auto date =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_hh-mm-ss-zzz"));
    QString filename = QStringLiteral("%1/%2_%3.png")
                           .arg(screenshot_path)
                           .arg(title_id, 16, 16, QLatin1Char{'0'})
                           .arg(date);

    if (!Common::FS::CreateDir(screenshot_path.toStdString()))
        return;

#ifdef _WIN32
    if (UISettings::values.enable_screenshot_save_as) {
        OnPauseGame();
        filename = QFileDialog::getSaveFileName(this, tr("Capture Screenshot"), filename,
                                                tr("PNG Image (*.png)"));
        OnStartGame();
        if (filename.isEmpty()) {
            return;
        }
    }
#endif
    render_window->CaptureScreenshot(filename);
}

#ifdef ENABLE_UPDATE_CHECKER
void MainWindow::OnEmulatorUpdateAvailable() {
    const auto result = update_future.result();
    if (result.failure == UpdateChecker::Failure::RateLimited) {
        statusBar()->showMessage(
            tr("Could not check for updates: GitHub rate limit reached. FritCheeLii will try again at "
               "the next start."),
            15000);
        return;
    }
    if (result.failure == UpdateChecker::Failure::Http) {
        statusBar()->showMessage(
            tr("Could not check for updates: GitHub answered with HTTP %1.").arg(result.status),
            15000);
        return;
    }
    if (!result.update) {
        return;
    }

    const auto& release = *result.update;
    const auto now = static_cast<unsigned long long>(QDateTime::currentSecsSinceEpoch());
    if (UISettings::values.skipped_update_tag.GetValue() == release.tag ||
        UISettings::values.update_remind_at.GetValue() > now) {
        return;
    }

    UpdateDialog dialog(release, this);
    switch (dialog.exec()) {
    case UpdateDialog::SkipVersion:
        UISettings::values.skipped_update_tag = release.tag;
        break;
    case QDialog::Rejected:
        UISettings::values.update_remind_at = now + 24 * 60 * 60;
        break;
    default:
        return;
    }
    OnSaveConfig();
}
#endif

void MainWindow::OnApplicationChanged(u64 program_id) {
    if (!emulation_running || program_id == 0)
        return;

    if (report_session && report_session->program_id != program_id) {
        report_session.reset();
        game_list->SetReportableProgramId(0);
    }

    std::string title_name;
    std::string title_version;

    const FileSys::PatchManager pm(program_id, QtCommon::system->GetFileSystemController(),
                                   QtCommon::system->GetContentProvider());
    if (const auto metadata = pm.GetControlMetadata(); metadata.first != nullptr) {
        title_version = metadata.first->GetVersionString();
        title_name = metadata.first->GetApplicationName();
    }
    if (title_name.empty()) {
        title_name = fmt::format("{:016X}", program_id);
    }

    if (const auto* process = QtCommon::system->Kernel().ApplicationProcess(); process != nullptr) {
        const auto instruction_set_suffix = process->Is64Bit() ? tr("(64-bit)") : tr("(32-bit)");
        title_name =
            tr("%1 %2", "%1 is the title name. %2 indicates if the title is 64-bit or 32-bit")
                .arg(QString::fromStdString(title_name), instruction_set_suffix)
                .toStdString();
    }

    LOG_INFO(Frontend, "Now running: {:016X} | {} | {}", program_id, title_name, title_version);

    UpdateWindowTitle(title_name, title_version,
                      QtCommon::system->GPU().Renderer().GetDeviceVendor());

    // Switch to record playtime for the running program
    if (play_time_manager)
        play_time_manager->SetProgramId(program_id);
}

void MainWindow::UpdateWindowTitle(std::string_view title_name, std::string_view title_version,
                                   std::string_view gpu_vendor) {
    static const std::string build_id = std::string{Common::g_build_id};
    static const std::string yuzu_title =
        fmt::format("FritCheeLii | {} | {}", FritchiiUi::Version, std::string{Common::g_compiler_id});

    const auto override_title =
        fmt::format(fmt::runtime(std::string(Common::g_title_bar_format_idle)), build_id);
    const auto window_title = override_title.empty() ? yuzu_title : override_title;

    if (title_name.empty()) {
        setWindowTitle(QString::fromStdString(window_title));
    } else {
        const auto run_title = [window_title, title_name, title_version, gpu_vendor]() {
            if (title_version.empty()) {
                return fmt::format("{} | {} | {}", window_title, title_name, gpu_vendor);
            }
            return fmt::format("{} | {} | {} | {}", window_title, title_name, title_version,
                               gpu_vendor);
        }();
        setWindowTitle(QString::fromStdString(run_title));
    }
}

std::string MainWindow::CreateTASFramesString(
    std::array<size_t, InputCommon::TasInput::PLAYER_NUMBER> frames) const {
    std::string string = "";
    size_t maxPlayerIndex = 0;
    for (size_t i = 0; i < frames.size(); i++) {
        if (frames[i] != 0) {
            if (maxPlayerIndex != 0)
                string += ", ";
            while (maxPlayerIndex++ != i)
                string += "0, ";
            string += std::to_string(frames[i]);
        }
    }
    return string;
}

QString MainWindow::GetTasStateDescription() const {
    auto [tas_status, current_tas_frame, total_tas_frames] = input_subsystem->GetTas()->GetStatus();
    std::string tas_frames_string = CreateTASFramesString(total_tas_frames);
    switch (tas_status) {
    case InputCommon::TasInput::TasState::Running:
        return tr("TAS state: Running %1/%2")
            .arg(current_tas_frame)
            .arg(QString::fromStdString(tas_frames_string));
    case InputCommon::TasInput::TasState::Recording:
        return tr("TAS state: Recording %1").arg(total_tas_frames[0]);
    case InputCommon::TasInput::TasState::Stopped:
        return tr("TAS state: Idle %1/%2")
            .arg(current_tas_frame)
            .arg(QString::fromStdString(tas_frames_string));
    default:
        return tr("TAS State: Invalid");
    }
}

void MainWindow::OnTasStateChanged() {
    bool is_running = false;
    bool is_recording = false;
    if (emulation_running) {
        const InputCommon::TasInput::TasState tas_status =
            std::get<0>(input_subsystem->GetTas()->GetStatus());
        is_running = tas_status == InputCommon::TasInput::TasState::Running;
        is_recording = tas_status == InputCommon::TasInput::TasState::Recording;
    }

    ui->action_TAS_Start->setText(is_running ? tr("&Stop Running") : tr("&Start"));
    ui->action_TAS_Record->setText(is_recording ? tr("Stop R&ecording") : tr("R&ecord"));

    ui->action_TAS_Start->setEnabled(emulation_running);
    ui->action_TAS_Record->setEnabled(emulation_running);
    ui->action_TAS_Reset->setEnabled(emulation_running);
}

void MainWindow::UpdateStatusBar() {
    if (QtCommon::emu_thread == nullptr || !QtCommon::system->IsPoweredOn()) {
        status_bar_update_timer.stop();
        return;
    }

    if (Settings::values.tas_enable)
        tas_label->setText(GetTasStateDescription());
    else
        tas_label->clear();

    auto results = QtCommon::system->GetAndResetPerfStats();
    auto& shader_notify = QtCommon::system->GPU().ShaderNotify();
    // On Vulkan: only what the driver is really compiling for the game. Pipelines loaded from
    // the saved binaries (about half a millisecond each) counted as "building" too, which read
    // as "the shader prebuild did not work".
    const int shaders_building =
        Settings::values.renderer_backend.GetValue() == Settings::RendererBackend::Vulkan
            ? Vulkan::PipelineBinaryCache::PipelinesCompiling()
            : shader_notify.ShadersBuilding();

    if (shaders_building > 0) {
        shader_building_label->setText(tr("Building: %n shader(s)", "", shaders_building));
        shader_building_label->setVisible(true);
    } else {
        shader_building_label->setVisible(false);
    }

    const auto bg_status = VideoCommon::ShaderWarm::GetBackgroundPrecacheStatus();
    if (bg_status.active && bg_status.total > 0) {
        const int pct = static_cast<int>(
            (std::min<u64>)(bg_status.done * 100 / bg_status.total, 100));
        if (bg_status.paused) {
            bg_precache_label->setText(tr("Shaders paused (%1%)").arg(pct));
            bg_precache_pause_btn->setText(QStringLiteral("▶"));
        } else {
            const bool in_initial_phase =
                bg_status.initial_total > 0 && bg_status.done < bg_status.initial_total;
            QString text = in_initial_phase
                               ? tr("Preparing shaders %1% (Initial)").arg(pct)
                               : tr("Preparing shaders %1%").arg(pct);
            if (bg_status.eta_seconds >= 60) {
                const u64 mins = (bg_status.eta_seconds + 30) / 60;
                text += tr(" • ~%1 min").arg(mins);
            } else if (bg_status.eta_seconds > 0) {
                text += tr(" • <1 min");
            }
            bg_precache_label->setText(text);
            bg_precache_pause_btn->setText(QStringLiteral("⏸"));
        }
        bg_precache_pause_btn->setEnabled(true);
        bg_precache_label->setVisible(true);
        bg_precache_pause_btn->setVisible(true);
    } else {
        bg_precache_label->setVisible(false);
        bg_precache_pause_btn->setVisible(false);
    }

    const auto res_info = Settings::values.resolution_info;
    const auto res_scale = res_info.up_factor;
    res_scale_label->setText(
        tr("Scale: %1x", "%1 is the resolution scaling factor").arg(res_scale));

    if (Settings::values.use_speed_limit.GetValue()) {
        emu_speed_label->setText(tr("Speed: %1% / %2%")
                                     .arg(results.emulation_speed * 100.0, 0, 'f', 0)
                                     .arg(Settings::SpeedLimit()));
    } else {
        emu_speed_label->setText(tr("Speed: %1%").arg(results.emulation_speed * 100.0, 0, 'f', 0));
    }

    const auto frame_gen = QtCommon::system->GPU().Renderer().GetFrameGenStatus();
    frame_gen_generating = frame_gen.generated_frames > frame_gen_frames;
    // Generated frames per second since the last update (the built-in generators count them).
    const auto frame_gen_now = std::chrono::steady_clock::now();
    const double frame_gen_seconds =
        std::chrono::duration<double>(frame_gen_now - frame_gen_sampled).count();
    const double generated_fps =
        frame_gen_generating && frame_gen_seconds > 0.05 && frame_gen_seconds < 30.0
            ? static_cast<double>(frame_gen.generated_frames - frame_gen_frames) / frame_gen_seconds
            : 0.0;
    frame_gen_sampled = frame_gen_now;
    frame_gen_frames = frame_gen.generated_frames;

    // AMD frame generation adds one frame per game frame after the emulator presents, where the
    // game's frame rate can't see it: show what reaches the screen while it generates.
    const bool amd_frame_gen = frame_gen_generating && Settings::values.frame_gen.GetValue() &&
                               Settings::FrameGenTypeInUse() ==
                                   Settings::FrameGenType::AmdFsr;
    // The built-in generators (Optical Flow, LSFG) present their frames themselves: the bar
    // showed the game's rate alone, which read as "frame generation is not counted" (a SteamOS
    // player's report). Show the game's frames plus the ones generated in the last interval.
    const bool built_in_frame_gen = !amd_frame_gen && frame_gen_generating && generated_fps > 0.0 &&
                                    Settings::values.frame_gen.GetValue();
    frame_gen_added_fps =
        amd_frame_gen ? results.average_game_fps : built_in_frame_gen ? generated_fps : 0.0;
    QString fpsText =
        amd_frame_gen
            ? tr("Game: %1 FPS (%2 + FG)")
                  .arg(std::round(results.average_game_fps * 2.0), 0, 'f', 0)
                  .arg(std::round(results.average_game_fps), 0, 'f', 0)
        : built_in_frame_gen
            ? tr("Game: %1 FPS (%2 + FG)")
                  .arg(std::round(results.average_game_fps + generated_fps), 0, 'f', 0)
                  .arg(std::round(results.average_game_fps), 0, 'f', 0)
            : tr("Game: %1 FPS").arg(std::round(results.average_game_fps), 0, 'f', 0);
    if (!m_fpsSuffix.isEmpty())
        fpsText = fpsText % QStringLiteral(" (%1)").arg(m_fpsSuffix);

    game_fps_label->setText(fpsText);

    emu_frametime_label->setText(tr("Frame: %1 ms").arg(results.frametime * 1000.0, 0, 'f', 2));
    frame_gen_state = frame_gen.state;
    frame_gen_idle_tag = QString::fromStdString(frame_gen.idle_tag);
    frame_gen_idle_reason = QString::fromStdString(frame_gen.idle_reason);
    UpdateFrameGenButton();

    const auto upscaler = QtCommon::system->GPU().Renderer().GetUpscalerStatus();
    upscale_running = upscaler.upscaled_frames > upscale_frames;
    upscale_frames = upscaler.upscaled_frames;
    upscale_name = QString::fromStdString(upscaler.name);
    // "1280x720 > 2560x1440 (2.0)": the render size, the output size and the upscale ratio.
    upscale_sizes = QStringLiteral("%1x%2 > %3x%4 (%5)")
                        .arg(upscaler.render_width)
                        .arg(upscaler.render_height)
                        .arg(upscaler.output_width)
                        .arg(upscaler.output_height)
                        .arg(upscaler.render_width != 0
                                 ? static_cast<double>(upscaler.output_width) /
                                       static_cast<double>(upscaler.render_width)
                                 : 0.0,
                             0, 'f', 1);
    upscale_idle_tag = QString::fromStdString(upscaler.idle_tag);
    upscale_idle_reason = QString::fromStdString(upscaler.idle_reason);
    UpdateUpscaleButton();

    // After the texts above are current: the performance bar shows them.
    emit statsUpdated(results, shader_notify);

    // "Scale: 1x" says nothing (and FSR needs 1x): the label shows only for another scale.
    res_scale_label->setVisible(res_scale != 1 || res_info.downscale);
    emu_speed_label->setVisible(!Settings::values.use_multi_core.GetValue());
    game_fps_label->setVisible(true);
    emu_frametime_label->setVisible(true);
    firmware_label->setVisible(false);
}

void MainWindow::SetStatusDetails(bool shown) {
    UISettings::values.show_status_details = shown;
    if (legacy_status_holder == nullptr) {
        return;
    }
    // After DETAILS, in the order build 11 had them.
    int position = statusBar()->layout() != nullptr ? 3 : 0;
    for (QPushButton* const button : {
             renderer_status_button, gpu_accuracy_button, dock_status_button,
             filter_status_button, aa_status_button,
#ifdef HAS_RESHADE
             post_shader_status_button,
#endif
         }) {
        if (button == nullptr) {
            continue;
        }
        if (shown) {
            statusBar()->insertPermanentWidget(position++, button);
            button->show();
            // Whole words: squeezed, they were cut to "ULKAN" and "ACCURATI".
            button->ensurePolished();
            button->setMinimumWidth(button->sizeHint().width());
        } else {
            statusBar()->removeWidget(button);
            button->setParent(legacy_status_holder);
        }
    }
    UpdateStatusButtons();
}

void MainWindow::UpdateGPUAccuracyButton() {
    const auto gpu_accuracy = Settings::values.gpu_accuracy.GetValue();
    const auto gpu_accuracy_text =
        ConfigurationShared::gpu_accuracy_texts_map.find(gpu_accuracy)->second;
    gpu_accuracy_button->setText(gpu_accuracy_text.toUpper());
    gpu_accuracy_button->setChecked(gpu_accuracy != Settings::GpuAccuracy::Low);
}

void MainWindow::UpdateDockedButton() {
    const auto console_mode = Settings::values.use_docked_mode.GetValue();
    dock_status_button->setChecked(Settings::IsDockedMode());
    dock_status_button->setText(
        ConfigurationShared::use_docked_mode_texts_map.find(console_mode)->second.toUpper());
}

void MainWindow::UpdateAPIText() {
    const auto api = Settings::values.renderer_backend.GetValue();
    const auto renderer_status_text =
        ConfigurationShared::renderer_backend_texts_map.find(api)->second;
    renderer_status_button->setText(renderer_status_text.toUpper());
}

void MainWindow::UpdateFilterText() {
    const auto filter = Settings::values.scaling_filter.GetValue();
    const auto filter_text = ConfigurationShared::scaling_filter_texts_map.find(filter)->second;
    filter_status_button->setText(filter_text.toUpper());
}

void MainWindow::UpdateAAText() {
    const auto aa_mode = Settings::values.anti_aliasing.GetValue();
    const auto aa_text = ConfigurationShared::anti_aliasing_texts_map.find(aa_mode)->second;
    aa_status_button->setText(aa_mode == Settings::AntiAliasing::None
                                  ? QStringLiteral(QT_TRANSLATE_NOOP("MainWindow", "NO AA"))
                                  : aa_text.toUpper());
}

#ifdef HAS_RESHADE
void MainWindow::UpdatePostShaderText() {
    const bool enabled = Settings::values.post_shader_enabled.GetValue();
    post_shader_status_button->setChecked(enabled);

    if (!enabled) {
        post_shader_status_button->setText(tr("NO FX"));
        return;
    }

    const std::string preset = VideoCore::GetActiveFxPreset();
    if (preset.empty()) {
        post_shader_status_button->setText(tr("FX"));
        return;
    }

    post_shader_status_button->setText(QString::fromStdString(preset).toUpper());
}
#endif

QString MainWindow::UpscaleStatusText() const {
    if (!upscale_status_button) {
        return QString{};
    }
    // The performance bar has room for the sizes; the status bar keeps them in the tooltip.
    return emulation_running && upscale_running
               ? upscale_name + QLatin1Char(' ') + upscale_sizes
               : upscale_status_button->text();
}

QString MainWindow::FrameGenStatusText() const {
    return frame_gen_status_button ? frame_gen_status_button->text() : QString{};
}

void MainWindow::UpdateUpscaleButton() {
    if (!upscale_status_button) {
        return;
    }
    const bool enabled = Settings::values.amd_fsr4.GetValue();
    if (!emulation_running) {
        upscale_status_button->setChecked(enabled);
        upscale_status_button->setText(enabled ? tr("FSR") : tr("NO FSR"));
        upscale_status_button->setToolTip(
            enabled ? tr("AMD FSR is on: it replaces Ocarina of Time's upscaler (Windows). Whether "
                         "it runs shows here once a game starts. Click to turn it off.")
                    : tr("AMD FSR is off. Click to turn it on."));
        return;
    }
    if (upscale_running) {
        upscale_status_button->setChecked(true);
        upscale_status_button->setText(UISettings::values.show_status_details.GetValue()
                                           ? upscale_name + QLatin1Char(' ') + upscale_sizes
                                           : upscale_name);
        upscale_status_button->setToolTip(
            tr("%1 is upscaling the game: %2 (render size > output size, upscale ratio).")
                .arg(upscale_name, upscale_sizes));
        return;
    }
    upscale_status_button->setChecked(false);
    upscale_status_button->setText(upscale_idle_tag.isEmpty()
                                       ? tr("FSR (IDLE)")
                                       : tr("FSR (%1)").arg(upscale_idle_tag));
    upscale_status_button->setToolTip(tr("AMD FSR is not upscaling. %1").arg(upscale_idle_reason));
}

void MainWindow::UpdateFrameGenButton() {
    const bool enabled = Settings::values.frame_gen.GetValue();
    frame_gen_status_button->setChecked(enabled);
    if (!enabled) {
        frame_gen_status_button->setText(tr("NO FG"));
        frame_gen_status_button->setToolTip(tr("Frame generation is off."));
        return;
    }

    // AMD FSR picked shows as AMD FSR, also where it runs as the built-in FSR 3 passes
    // (FrameGenTypeInUse says Optical Flow there, the path they share).
    const bool amd = Settings::values.frame_gen_type.GetValue() == Settings::FrameGenType::AmdFsr;
    const auto fg_it = ConfigurationShared::frame_gen_type_texts_map.find(
        amd ? Settings::FrameGenType::AmdFsr : Settings::FrameGenTypeInUse());
    const QString type = (fg_it != ConfigurationShared::frame_gen_type_texts_map.end()
                              ? fg_it->second
                              : QStringLiteral("Optical Flow"))
                             .toUpper();
    const u32 target_rate = Settings::values.frame_gen_target_rate.GetValue();
    // AMD's frame generation always adds one frame per game frame.
    const QString mode = amd ? tr("FG %1 2X").arg(type)
                         : target_rate == 0
                             ? tr("FG %1 %2X").arg(type).arg(Settings::FrameGenMultiplier())
                             : tr("FG %1 AUTO").arg(type);
    const QString target = target_rate == 0 || amd
                               ? QString()
                               : tr(" It adds up to %1 frames per game frame to reach %2 FPS.")
                                     .arg(Settings::MAX_FRAME_GEN_MULTIPLIER - 1)
                                     .arg(target_rate);

    if (!emulation_running) {
        frame_gen_status_button->setText(mode);
        frame_gen_status_button->setToolTip(
            tr("Frame generation is on.%1 Whether it runs shows here once a game starts.")
                .arg(target));
        return;
    }

    QString unavailable;
    switch (frame_gen_state) {
    case VideoCore::FrameGenState::Pending:
    case VideoCore::FrameGenState::Running:
        break;
    case VideoCore::FrameGenState::UnsupportedRenderer:
        unavailable = tr("Frame generation needs the Vulkan renderer.");
        break;
    case VideoCore::FrameGenState::UnsupportedBuild:
        unavailable = tr("This build was compiled without frame generation.");
        break;
    case VideoCore::FrameGenState::UnsupportedGpu:
        unavailable = tr("This GPU lacks Vulkan features LSFG needs (Vulkan memory model, null "
                         "descriptors and 16-bit floats). The Optical Flow type may still work.");
        break;
    case VideoCore::FrameGenState::UnsupportedSurface:
        unavailable = tr("This GPU can't write to the window's swapchain format from a shader, so "
                         "generated frames can't be presented.");
        break;
    case VideoCore::FrameGenState::MissingLosslessDll:
        unavailable = tr("LSFG needs Lossless.dll from Lossless Scaling in the \"lossless\" folder "
                         "of the user directory. It is missing or could not be loaded.");
        break;
    }

    if (!unavailable.isEmpty()) {
        frame_gen_status_button->setChecked(false);
        frame_gen_status_button->setText(tr("FG UNAVAILABLE"));
        frame_gen_status_button->setToolTip(
            tr("Frame generation is on but not running. %1").arg(unavailable));
        return;
    }

    if (frame_gen_generating) {
        frame_gen_status_button->setText(mode);
        frame_gen_status_button->setToolTip(tr("Frame generation is running.%1").arg(target));
        return;
    }

    if (amd && !frame_gen_idle_tag.isEmpty()) {
        // Why AMD's frame generation isn't generating (wrong resolution, restart, menus...).
        frame_gen_status_button->setText(tr("%1 (%2)").arg(mode, frame_gen_idle_tag));
        frame_gen_status_button->setToolTip(
            tr("AMD frame generation is on but not generating. %1").arg(frame_gen_idle_reason));
        return;
    }
    const QString target_met =
        target_rate == 0
            ? QString()
            : tr(" It also pauses while the game already reaches %1 FPS.").arg(target_rate);
    frame_gen_status_button->setText(tr("%1 (IDLE)").arg(mode));
    frame_gen_status_button->setToolTip(
        tr("Frame generation is on but generated no frames in the last half second. It pauses "
           "while it warms up, for a second after a frame takes longer than 100 ms, and while "
           "frames arrive in bursts.%1")
            .arg(target_met));
}

void MainWindow::UpdateVolumeUI() {
    const auto volume_value = static_cast<int>(Settings::values.volume.GetValue());
    volume_slider->setValue(volume_value);
    if (Settings::values.audio_muted) {
        volume_button->setChecked(false);
        volume_button->setText(tr("VOLUME: MUTE"));
    } else {
        volume_button->setChecked(true);
        volume_button->setText(tr("VOLUME: %1%", "Volume percentage (e.g. 50%)").arg(volume_value));
    }
}

void MainWindow::UpdateStatusButtons() {
    renderer_status_button->setChecked(Settings::values.renderer_backend.GetValue() ==
                                       Settings::RendererBackend::Vulkan);
    UpdateAPIText();
    UpdateGPUAccuracyButton();
    UpdateDockedButton();
#ifdef _WIN32
    UpdateWindowsPowerButton();
#endif
    UpdateFilterText();
    UpdateAAText();
    UpdateFrameGenButton();
    UpdateVolumeUI();
}

#ifdef _WIN32
void MainWindow::UpdateWindowsPowerButton() {
    if (power_mode_button == nullptr) {
        return;
    }
    const bool turbo_pref = UISettings::values.windows_turbo_power.GetValue();
    const bool turbo_now = Common::Windows::IsTurboPowerActive();
    const std::string plan_raw = Common::Windows::GetActivePowerPlanName();
    const QString plan_name =
        plan_raw.empty() ? tr("Desconhecido") : QString::fromStdString(plan_raw);

    power_mode_button->setChecked(turbo_now || turbo_pref);
    if (turbo_now) {
        power_mode_button->setText(tr("PWR: TURBO"));
        power_mode_button->setStyleSheet(QStringLiteral(
            "QPushButton { background: transparent; border: none; padding: 3px 10px; border-radius: 6px; color: #fbbf24; font-weight: bold; }"
            "QPushButton:hover { background: #1f1f24; color: #fde68a; }"));
    } else if (turbo_pref) {
        power_mode_button->setText(tr("PWR: TURBO (ARMADO)"));
        power_mode_button->setStyleSheet(QStringLiteral(
            "QPushButton { background: transparent; border: none; padding: 3px 10px; border-radius: 6px; color: #38bdf8; font-weight: bold; }"
            "QPushButton:hover { background: #1f1f24; color: #7dd3fc; }"));
    } else {
        power_mode_button->setText(tr("PWR: SUAVE"));
        power_mode_button->setStyleSheet(QString());
    }

    const QString mode_desc = turbo_now
        ? tr("Modo Turbo ATIVO agora (Desempenho Máximo + Prioridade Alta).")
        : (turbo_pref
               ? tr("Modo Turbo ARMADO: ativará Desempenho Máximo ao iniciar um jogo.")
               : tr("Modo Suave ativo (Prioridade Acima do Normal + Timer 0.5ms, menor temperatura)."));
    power_mode_button->setToolTip(
        tr("%1\nPlano real do Windows: %2\nClique esq.: Alternar Suave/Turbo  |  Clique dir.: Otimizações do Windows")
            .arg(mode_desc, plan_name));
}

void MainWindow::OnWindowsTweaksDialog() {
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Otimizações do Windows — FritCheeLii"));
    dlg.setMinimumWidth(480);

    auto* root = new QVBoxLayout(&dlg);

    auto* grp_safe = new QGroupBox(tr("Ajustes Seguros (sem Admin)"), &dlg);
    auto* lay_safe = new QVBoxLayout(grp_safe);

    const std::string plan_raw = Common::Windows::GetActivePowerPlanName();
    const QString plan_name =
        plan_raw.empty() ? tr("Desconhecido") : QString::fromStdString(plan_raw);
    auto* lbl_plan = new QLabel(tr("Plano de energia ativo agora no Windows: %1").arg(plan_name), grp_safe);
    lay_safe->addWidget(lbl_plan);

    auto* chk_turbo = new QCheckBox(
        tr("Modo Turbo em jogo (Desempenho Máximo + Prioridade Alta; restaura ao sair)"),
        grp_safe);
    chk_turbo->setChecked(UISettings::values.windows_turbo_power.GetValue());
    connect(chk_turbo, &QCheckBox::toggled, this, [this, lbl_plan](bool checked) {
        UISettings::values.windows_turbo_power.SetValue(checked);
        if (emulation_running) {
            if (checked) {
                Common::Windows::EnterTurboPowerMode();
            } else {
                Common::Windows::LeaveTurboPowerMode();
            }
        }
        UpdateWindowsPowerButton();
        const std::string cur_raw = Common::Windows::GetActivePowerPlanName();
        const QString cur_name =
            cur_raw.empty() ? tr("Desconhecido") : QString::fromStdString(cur_raw);
        lbl_plan->setText(tr("Plano de energia ativo agora no Windows: %1").arg(cur_name));
    });
    lay_safe->addWidget(chk_turbo);

    auto* chk_dvr = new QCheckBox(
        tr("Modo de Jogo ON + GameDVR OFF (evita perda de VRAM/1% Low por gravação oculta)"),
        grp_safe);
    chk_dvr->setChecked(Common::Windows::IsGameDvrOptimized());
    connect(chk_dvr, &QCheckBox::toggled, this, [](bool checked) {
        Common::Windows::SetGameDvrOptimized(checked);
    });
    lay_safe->addWidget(chk_dvr);

    auto* chk_fso = new QCheckBox(
        tr("Desativar Otimizações de Tela Cheia + Corrigir DPI no FritCheeLii"),
        grp_safe);
    chk_fso->setChecked(Common::Windows::IsSelfFsoDpiDisabled());
    connect(chk_fso, &QCheckBox::toggled, this, [](bool checked) {
        Common::Windows::SetSelfFsoDpiDisabled(checked);
    });
    lay_safe->addWidget(chk_fso);

    root->addWidget(grp_safe);

    auto* grp_diag = new QGroupBox(tr("Diagnóstico do Sistema (Somente Leitura)"), &dlg);
    auto* lay_diag = new QVBoxLayout(grp_diag);
    const bool vbs_on = Common::Windows::IsVbsRegistryEnabled();
    const bool hags_on = Common::Windows::IsHagsRegistryEnabled();
    auto* lbl_vbs = new QLabel(
        tr("• VBS / Integridade de Memória: %1")
            .arg(vbs_on ? tr("ATIVO (desativar pode liberar +3% a 10% de FPS/1% Low)")
                        : tr("DESATIVADO (ótimo para desempenho)")),
        grp_diag);
    auto* lbl_hags = new QLabel(
        tr("• HAGS (Agendamento de GPU): %1")
            .arg(hags_on ? tr("ATIVO (em GPUs 4GB VRAM pode usar mais memória)")
                         : tr("DESATIVADO (recomendado para 4GB VRAM/emuladores)")),
        grp_diag);
    auto* lbl_hint = new QLabel(
        tr("Dica: ajustes de VBS/HAGS/Defender exigem Admin e podem ser feitos pelo W3Y Game Booster."),
        grp_diag);
    lbl_hint->setWordWrap(true);
    lay_diag->addWidget(lbl_vbs);
    lay_diag->addWidget(lbl_hags);
    lay_diag->addWidget(lbl_hint);
    root->addWidget(grp_diag);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    root->addWidget(buttons);

    dlg.exec();
}

void MainWindow::OnToggleWindowsPowerMode() {
    const bool next_turbo = !UISettings::values.windows_turbo_power.GetValue();
    UISettings::values.windows_turbo_power.SetValue(next_turbo);

    if (emulation_running) {
        if (next_turbo) {
            Common::Windows::EnterTurboPowerMode();
            statusBar()->showMessage(
                tr("Modo Turbo ativado (Desempenho Máximo + Prioridade Alta)."), 4000);
        } else {
            Common::Windows::LeaveTurboPowerMode();
            statusBar()->showMessage(
                tr("Modo Suave restaurado (plano original do Windows)."), 4000);
        }
    } else {
        statusBar()->showMessage(
            next_turbo
                ? tr("Modo Turbo armado: ativará Desempenho Máximo ao iniciar o jogo.")
                : tr("Modo Suave selecionado (padrão mais frio)."),
            4000);
    }
    UpdateWindowsPowerButton();
}
#endif

// TODO(crueter): Use this for game list stuff
void MainWindow::UpdateUISettings() {
    if (!ui->action_Fullscreen->isChecked()) {
        UISettings::values.geometry = saveGeometry();
        UISettings::values.renderwindow_geometry = render_window->saveGeometry();
    }
    UISettings::values.state = saveState();
    UISettings::values.single_window_mode = ui->action_Single_Window_Mode->isChecked();
    UISettings::values.fullscreen = ui->action_Fullscreen->isChecked();
    UISettings::values.show_filter_bar = ui->action_Show_Filter_Bar->isChecked();
    UISettings::values.show_status_bar = ui->action_Show_Status_Bar->isChecked();
    UISettings::values.show_perf_overlay = ui->action_Show_Performance_Overlay->isChecked();

    UISettings::values.first_start = false;

    Settings::values.enable_overlay = ui->action_Enable_Overlay_Applet->isChecked();
}

void MainWindow::UpdateInputDrivers() {
    if (!input_subsystem)
        return;
    input_subsystem->PumpEvents();
}

void MainWindow::HideMouseCursor() {
    if (QtCommon::emu_thread == nullptr && UISettings::values.hide_mouse) {
        mouse_hide_timer.stop();
        ShowMouseCursor();
        return;
    }
    render_window->setCursor(QCursor(Qt::BlankCursor));
}

void MainWindow::ShowMouseCursor() {
    render_window->unsetCursor();
    if (QtCommon::emu_thread != nullptr && UISettings::values.hide_mouse)
        mouse_hide_timer.start();
}

void MainWindow::OnMouseActivity() {
    if (!Settings::values.mouse_panning) {
        ShowMouseCursor();
    }
}

void MainWindow::OnCheckFirmwareDecryption(bool prompt) {
    if (!ContentManager::AreKeysPresent() && !prompt) {
        // At startup only log it: loose ExeFS/RomFS dumps (all Switch 2 games so far) need no
        // keys, and a modal question blocked every unattended launch. Tools > Install Decryption
        // Keys still installs them.
        LOG_WARNING(Frontend, "Decryption keys are missing: NCA, NSP and XCI games need them");
    } else if (!ContentManager::AreKeysPresent()) {
        const auto res = QtCommon::Frontend::Warning(
            tr("Derivation Components Missing"),
            tr("Decryption keys are missing. Install them now?"),
            QtCommon::Frontend::StandardButton::Yes | QtCommon::Frontend::StandardButton::No);

        if (res == QtCommon::Frontend::StandardButton::Yes)
            OnInstallDecryptionKeys();
    }

    SetFirmwareVersion();
    UpdateMenuState();
}

#ifdef __unix__
void MainWindow::OnCheckGraphicsBackend() {
    const QString platformName = QGuiApplication::platformName();
    const QByteArray qtPlatform = qgetenv("QT_QPA_PLATFORM");

    if (platformName == QStringLiteral("xcb") || qtPlatform == "xcb")
        return;

    const bool isWayland =
        platformName.startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive) ||
        qtPlatform.startsWith("wayland");
    if (!isWayland)
        return;

    const bool currently_hidden = UISettings::values.gui_hide_backend_warning.GetValue();
    if (currently_hidden)
        return;

    QMessageBox msgbox(this);
    msgbox.setWindowTitle(tr("Wayland Detected!"));
    msgbox.setText(
        tr("Wayland is known to have significant performance issues and mysterious bugs.\n"
           "It's recommended to use X11 instead.\n\n"
           "Would you like to force it for future launches?"));
    msgbox.setIcon(QMessageBox::Warning);

    QPushButton* okButton = msgbox.addButton(tr("Use X11"), QMessageBox::AcceptRole);
    msgbox.addButton(tr("Continue with Wayland"), QMessageBox::RejectRole);
    msgbox.setDefaultButton(okButton);

    QCheckBox* cb = new QCheckBox(tr("Don't show again"), &msgbox);
    cb->setChecked(currently_hidden);
    msgbox.setCheckBox(cb);

    msgbox.exec();

    const bool hide = cb->isChecked();
    if (hide != currently_hidden) {
        UISettings::values.gui_hide_backend_warning.SetValue(hide);
    }

    if (msgbox.clickedButton() == okButton) {
        UISettings::values.gui_force_x11.SetValue(true);
        GraphicsBackend::SetForceX11(true);
        QMessageBox::information(this, tr("Restart Required"),
                                 tr("Restart FritCheeLii to apply the X11 backend."));
    }
}
#endif

bool MainWindow::CheckFirmwarePresence() {
    return FirmwareManager::CheckFirmwarePresence(*QtCommon::system.get());
}

void MainWindow::SetFirmwareVersion() {
    const auto pair = FirmwareManager::GetFirmwareVersion(*QtCommon::system.get());
    const auto firmware_data = pair.first;
    const auto result = pair.second;

    if (result.IsError() || !CheckFirmwarePresence()) {
        LOG_INFO(Frontend, "Installed firmware: No firmware available");
        ui->menu_Applets->setEnabled(false);
        ui->menu_Create_Shortcuts->setEnabled(false);
        firmware_label->setVisible(false);
        return;
    }

    firmware_label->setVisible(true);
    ui->menu_Applets->setEnabled(true);
    ui->menu_Create_Shortcuts->setEnabled(true);

    const std::string display_version(firmware_data.display_version.data());
    const std::string display_title(firmware_data.display_title.data());

    LOG_INFO(Frontend, "Installed firmware: {}", display_version);

    firmware_label->setText(QString::fromStdString(display_version));
    firmware_label->setToolTip(QString::fromStdString(display_title));
}

void MainWindow::SetFPSSuffix() {
    switch (Settings::values.current_speed_mode.GetValue()) {
    case Settings::SpeedMode::Slow:
        m_fpsSuffix = tr("Slow");
        break;
    case Settings::SpeedMode::Turbo:
        m_fpsSuffix = tr("Turbo");
        break;
    case Settings::SpeedMode::Standard:
        const bool limited = Settings::values.use_speed_limit.GetValue();
        m_fpsSuffix = limited ? QString{} : tr("Unlocked");
        break;
    }
}

bool MainWindow::SelectRomFSDumpTarget(const FileSys::ContentProvider& installed, u64 program_id,
                                       u64* selected_title_id, u8* selected_content_record_type) {
    using ContentInfo = std::tuple<u64, FileSys::TitleType, FileSys::ContentRecordType>;
    boost::container::flat_set<ContentInfo> available_title_ids;

    const auto RetrieveEntries = [&](FileSys::TitleType title_type,
                                     FileSys::ContentRecordType record_type) {
        const auto entries = installed.ListEntriesFilter(title_type, record_type);
        for (const auto& entry : entries) {
            if (FileSys::GetBaseTitleID(entry.title_id) == program_id &&
                installed.GetEntry(entry)->GetStatus() == Loader::ResultStatus::Success) {
                available_title_ids.insert({entry.title_id, title_type, record_type});
            }
        }
    };

    RetrieveEntries(FileSys::TitleType::Application, FileSys::ContentRecordType::Program);
    RetrieveEntries(FileSys::TitleType::Application, FileSys::ContentRecordType::HtmlDocument);
    RetrieveEntries(FileSys::TitleType::Application, FileSys::ContentRecordType::LegalInformation);
    RetrieveEntries(FileSys::TitleType::AOC, FileSys::ContentRecordType::Data);

    if (available_title_ids.empty()) {
        return false;
    }

    size_t title_index = 0;

    if (available_title_ids.size() > 1) {
        QStringList list;
        for (auto& [title_id, title_type, record_type] : available_title_ids) {
            const auto hex_title_id = QString::fromStdString(fmt::format("{:X}", title_id));
            if (record_type == FileSys::ContentRecordType::Program) {
                list.push_back(QStringLiteral("Program [%1]").arg(hex_title_id));
            } else if (record_type == FileSys::ContentRecordType::HtmlDocument) {
                list.push_back(QStringLiteral("HTML document [%1]").arg(hex_title_id));
            } else if (record_type == FileSys::ContentRecordType::LegalInformation) {
                list.push_back(QStringLiteral("Legal information [%1]").arg(hex_title_id));
            } else {
                list.push_back(
                    QStringLiteral("DLC %1 [%2]").arg(title_id & 0x7FF).arg(hex_title_id));
            }
        }

        bool ok;
        const auto res = QInputDialog::getItem(
            this, tr("Select RomFS Dump Target"),
            tr("Please select which RomFS you would like to dump."), list, 0, false, &ok);
        if (!ok) {
            return false;
        }

        title_index = list.indexOf(res);
    }

    const auto& [title_id, title_type, record_type] = *available_title_ids.nth(title_index);
    *selected_title_id = title_id;
    *selected_content_record_type = static_cast<u8>(record_type);
    return true;
}

bool MainWindow::ConfirmClose() {
    if (QtCommon::emu_thread == nullptr ||
        UISettings::values.confirm_before_stopping.GetValue() == ConfirmStop::Ask_Never)
        return true;

    if (!QtCommon::system->GetExitLocked() &&
        UISettings::values.confirm_before_stopping.GetValue() == ConfirmStop::Ask_Based_On_Game)
        return true;

    const auto text = tr("Are you sure you want to close FritCheeLii?");
    return question(this, tr("FritCheeLii"), text);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!close_pending && !ConfirmClose()) {
        event->ignore();
        return;
    }
    close_pending = true;
    game_list->SetScanEnabled(false);
    if (boot_in_progress) {
        event->ignore();
        return;
    }
    if (QtCommon::emu_thread && emulation_running) {
        event->ignore();
        if (!QtCommon::emu_thread->isRunning()) {
            OnEmulationStopped();
            return;
        }
        if (OnShutdownBegin()) {
            OnShutdownBeginDialog();
        }
        return;
    }
    LOG_INFO(Frontend, "Closing frontend after emulation cleanup");

    UpdateUISettings();
    game_list->SaveInterfaceLayout();
    UISettings::SaveWindowState();
    hotkey_registry.SaveHotkeys();

    // Unload controllers early
    controller_dialog->UnloadController();
    game_list->UnloadController();

    // Shutdown session if the emu thread is active...
    if (QtCommon::emu_thread != nullptr)
        ShutdownGame();

    render_window->close();
    multiplayer_state->Close();
    QtCommon::system->HIDCore().UnloadInputDevices();
    Network::Shutdown();

    QWidget::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    emit sizeChanged(event->size());
}

void MainWindow::moveEvent(QMoveEvent* event) {
    auto window_frame_height = frameGeometry().height() - geometry().height();
    emit positionChanged(event->pos() - QPoint{0, window_frame_height});
}

static bool IsSingleFileDropEvent(const QMimeData* mime) {
    return mime->hasUrls() && mime->urls().length() == 1;
}

void MainWindow::AcceptDropEvent(QDropEvent* event) {
    if (IsSingleFileDropEvent(event->mimeData())) {
        event->setDropAction(Qt::DropAction::LinkAction);
        event->accept();
    }
}

bool MainWindow::DropAction(QDropEvent* event) {
    if (!IsSingleFileDropEvent(event->mimeData())) {
        return false;
    }

    const QMimeData* mime_data = event->mimeData();
    const QString& filename = mime_data->urls().at(0).toLocalFile();

    if (emulation_running && QFileInfo(filename).suffix() == QStringLiteral("bin")) {
        // Amiibo
        LoadAmiibo(filename);
    } else {
        // Game
        if (ConfirmChangeGame()) {
            BootGame(filename, ApplicationAppletParameters());
        }
    }
    return true;
}

void MainWindow::dropEvent(QDropEvent* event) {
    DropAction(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    AcceptDropEvent(event);
}

void MainWindow::dragMoveEvent(QDragMoveEvent* event) {
    AcceptDropEvent(event);
}

bool MainWindow::ConfirmChangeGame() {
    if (QtCommon::emu_thread == nullptr)
        return true;

    // Use custom question to link controller navigation
    return question(
        this, tr("FritCheeLii"),
        tr("Are you sure you want to stop the emulation? Any unsaved progress will be lost."),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
}

bool MainWindow::ConfirmForceLockedExit() {
    if (QtCommon::emu_thread == nullptr)
        return true;

    const auto text = tr("The currently running application has requested FritCheeLii to not exit.\n\n"
                         "Would you like to bypass this and exit anyway?");

    return question(this, tr("FritCheeLii"), text);
}

void MainWindow::RequestGameExit() {
    if (!QtCommon::system->IsPoweredOn())
        return;

    QtCommon::system->SetExitRequested(true);
    QtCommon::system->GetAppletManager().RequestExit();
}

void MainWindow::filterBarSetChecked(bool state) {
    ui->action_Show_Filter_Bar->setChecked(state);
    emit(OnToggleFilterBar());
}

static void AdjustLinkColor() {
    QPalette new_pal(qApp->palette());

    if (UISettings::IsDarkTheme())
        new_pal.setColor(QPalette::Link, QColor(0, 190, 255, 255));
    else
        new_pal.setColor(QPalette::Link, QColor(0, 140, 200, 255));

    if (qApp->palette().color(QPalette::Link) != new_pal.color(QPalette::Link))
        qApp->setPalette(new_pal);
}

void MainWindow::UpdateUITheme() {
    const QString default_theme = QString::fromUtf8(UISettings::themes[size_t(UISettings::default_theme)].second);
    QString current_theme = QString::fromStdString(UISettings::values.theme);

    if (current_theme.isEmpty())
        current_theme = default_theme;

#ifdef _WIN32
    QIcon::setThemeName(current_theme);
    AdjustLinkColor();
#else
    if (current_theme == QStringLiteral("default") || current_theme == QStringLiteral("colorful")) {
        QIcon::setThemeName(current_theme == QStringLiteral("colorful") ? current_theme : startup_icon_theme);
        QIcon::setThemeSearchPaths(QStringList(default_theme_paths));
        if (isDarkMode()) {
            current_theme = QStringLiteral("default_dark");
        }
    } else {
        QIcon::setThemeName(current_theme);
        QIcon::setThemeSearchPaths(QStringList(QStringLiteral(":/icons")));
        AdjustLinkColor();
    }
#endif

    if (FritchiiUi::ApplyTheme()) {
        setStyleSheet(QString{});
#ifdef _WIN32
        RemoveTitlebarFilter();
        ApplyGlobalDarkTitlebar(true);
#endif
        return;
    }

    if (current_theme != default_theme) {
        QString theme_uri{QStringLiteral(":%1/style.qss").arg(current_theme)};
        QFile f(theme_uri);
        if (!f.open(QFile::ReadOnly | QFile::Text)) {
            LOG_ERROR(Frontend, "Unable to open style \"{}\", fallback to the default theme",
                      UISettings::values.theme);
            current_theme = default_theme;
        }
    }

    // The CheezyEmu theme's rounded font (Nunito, SIL Open Font License, fonts/ in the theme).
    if (static bool fonts_loaded = false; !fonts_loaded) {
        fonts_loaded = true;
        if (QFontDatabase::addApplicationFont(QStringLiteral(":/cheezy/fonts/Nunito.ttf")) < 0) {
            LOG_WARNING(Frontend, "Could not load the Nunito font");
        }
    }
    QString theme_uri{QStringLiteral(":%1/style.qss").arg(current_theme)};
    QFile f(theme_uri);
    if (f.open(QFile::ReadOnly | QFile::Text)) {
        QTextStream ts(&f);
        // The Customize menu's colours and button shape (CheezyEmu theme only).
        CheezyTheme::Configure(
            QColor(QString::fromStdString(UISettings::values.theme_accent.GetValue())),
            QColor(QString::fromStdString(UISettings::values.theme_background.GetValue())),
            static_cast<CheezyTheme::Shape>(
                (std::min)(UISettings::values.theme_shape.GetValue(), 2U)));
        QString stylesheet = ts.readAll();
        if (current_theme == QStringLiteral("cheezy")) {
            stylesheet = CheezyTheme::Transform(stylesheet);
        }
        qApp->setStyleSheet(stylesheet);
        setStyleSheet(QString{});
    } else {
        LOG_ERROR(Frontend, "Unable to set style \"{}\", stylesheet file not found",
                  UISettings::values.theme);
        qApp->setStyleSheet({});
        setStyleSheet({});
    }

#ifdef _WIN32
    RemoveTitlebarFilter();
    ApplyGlobalDarkTitlebar(UISettings::IsDarkTheme());
#endif
}

void MainWindow::LoadTranslation() {
    bool loaded;

    if (UISettings::values.language.GetValue().empty()) {
        // If the selected language is empty, use system locale
        loaded = translator.load(QLocale(), {}, {}, QStringLiteral(":/languages/"));
    } else {
        // Otherwise load from the specified file
        loaded = translator.load(QString::fromStdString(UISettings::values.language.GetValue()),
                                 QStringLiteral(":/languages/"));
    }

    if (loaded)
        qApp->installTranslator(&translator);
    else
        UISettings::values.language = std::string("en");
}

void MainWindow::OnLanguageChanged(const QString& locale) {
    if (UISettings::values.language.GetValue() != std::string("en"))
        qApp->removeTranslator(&translator);

    QList<QAction*> actions = game_size_actions->actions();
    for (size_t i = 0; i < default_game_icon_sizes.size(); i++) {
        actions.at(i)->setText(GetTranslatedGameIconSize(i));
    }

    UISettings::values.language = locale.toStdString();
    LoadTranslation();
    ui->retranslateUi(this);
    multiplayer_state->retranslateUi();
    UpdateWindowTitle();
}

void MainWindow::SetDiscordEnabled([[maybe_unused]] bool state) {
#ifdef USE_DISCORD_PRESENCE
    if (state)
        discord_rpc = std::make_unique<DiscordRPC::DiscordImpl>(*QtCommon::system);
    else
        discord_rpc = std::make_unique<DiscordRPC::NullImpl>();
#else
    discord_rpc = std::make_unique<DiscordRPC::NullImpl>();
#endif
    discord_rpc->Update();
}

void MainWindow::SetGamemodeEnabled(bool state) {
    if (emulation_running) {
        if (state)
            Common::FeralGamemode::Start();
        else
            Common::FeralGamemode::Stop();
    }
}

void MainWindow::changeEvent(QEvent* event) {
#ifdef __unix__
    // PaletteChange event appears to only reach so far into the GUI, explicitly asking to
    // UpdateUITheme is a decent work around
    if (event->type() == QEvent::PaletteChange) {
        const QPalette test_palette(qApp->palette());
        const QString current_theme = QString::fromStdString(UISettings::values.theme);
        // Keeping eye on QPalette::Window to avoid looping. QPalette::Text might be useful too
        static QColor last_window_color;
        const QColor window_color = test_palette.color(QPalette::Active, QPalette::Window);
        if (last_window_color != window_color && (current_theme == QStringLiteral("default") ||
                                                  current_theme == QStringLiteral("colorful"))) {
            UpdateUITheme();
        }
        last_window_color = window_color;
    }
#endif // __unix__
    QWidget::changeEvent(event);
}

Service::AM::FrontendAppletParameters MainWindow::ApplicationAppletParameters() {
    return Service::AM::FrontendAppletParameters{
        .applet_id = Service::AM::AppletId::Application,
        .applet_type = Service::AM::AppletType::Application,
    };
}

Service::AM::FrontendAppletParameters MainWindow::LibraryAppletParameters(
    u64 program_id, Service::AM::AppletId applet_id) {
    return Service::AM::FrontendAppletParameters{
        .program_id = program_id,
        .applet_id = applet_id,
        .applet_type = Service::AM::AppletType::LibraryApplet,
    };
}

void VolumeButton::wheelEvent(QWheelEvent* event) {

    int num_degrees = event->angleDelta().y() / 8;
    int num_steps = (num_degrees / 15) * scroll_multiplier;
    // Stated in QT docs: Most mouse types work in steps of 15 degrees, in which case the delta
    // value is a multiple of 120; i.e., 120 units * 1/8 = 15 degrees.

    if (num_steps > 0) {
        Settings::values.volume.SetValue(
            (std::min)(200, Settings::values.volume.GetValue() + num_steps));
    } else {
        Settings::values.volume.SetValue(
            (std::max)(0, Settings::values.volume.GetValue() + num_steps));
    }

    scroll_multiplier = (std::min)(MaxMultiplier, scroll_multiplier * 2);
    scroll_timer.start(100); // reset the multiplier if no scroll event occurs within 100 ms

    emit VolumeChanged();
    event->accept();
}

void VolumeButton::ResetMultiplier() {
    scroll_multiplier = 1;
}

#ifdef main
#undef main
#endif

#if !defined(QT_STATICPLUGIN) || defined(__APPLE__)
#define VMA_IMPLEMENTATION 1
#include "video_core/vulkan_common/vma.h"
#endif
