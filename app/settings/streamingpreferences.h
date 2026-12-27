#pragma once

#include <QObject>
#include <QRect>
#include <QSettings>
#include <QSize>
#include <QVariantList>
#include <QQmlEngine>
#include <QTimer>

#include <atomic>

#include <SDL.h>

class StreamingPreferences : public QObject
{
    Q_OBJECT

public:
    static StreamingPreferences* get(QQmlEngine *qmlEngine = nullptr);

    Q_INVOKABLE static int
    getDefaultBitrate(int width, int height, int fps, bool yuv444);

    Q_INVOKABLE void save();

    // Only lastPc, when it isn't the stored one. What another running Pheme changed stays.
    Q_INVOKABLE void saveLastPc();

    void reload();

    enum AudioConfig
    {
        AC_STEREO,
        AC_51_SURROUND,
        AC_71_SURROUND
    };
    Q_ENUM(AudioConfig)

    enum VideoCodecConfig
    {
        VCC_AUTO,
        VCC_FORCE_H264,
        VCC_FORCE_HEVC,
        VCC_FORCE_HEVC_HDR_DEPRECATED, // Kept for backwards compatibility
        VCC_FORCE_AV1
    };
    Q_ENUM(VideoCodecConfig)

    enum VideoDecoderSelection
    {
        VDS_AUTO,
        VDS_FORCE_HARDWARE,
        VDS_FORCE_SOFTWARE
    };
    Q_ENUM(VideoDecoderSelection)

    enum WindowMode
    {
        WM_FULLSCREEN,
        WM_FULLSCREEN_DESKTOP,
        WM_WINDOWED
    };
    Q_ENUM(WindowMode)

    enum UIDisplayMode
    {
        UI_WINDOWED,
        UI_MAXIMIZED,
        UI_FULLSCREEN
    };
    Q_ENUM(UIDisplayMode)

    // Renderer backend preference
    enum RendererBackend
    {
        RB_AUTO,
        RB_VULKAN,
        RB_OPENGL,
    };
    Q_ENUM(RendererBackend)

    // New entries must go at the end of the enum
    // to avoid renumbering existing entries (which
    // would affect existing user preferences).
    enum Language
    {
        LANG_AUTO,
        LANG_EN,
        LANG_FR,
        LANG_ZH_CN,
        LANG_DE,
        LANG_NB_NO,
        LANG_RU,
        LANG_ES,
        LANG_JA,
        LANG_VI,
        LANG_TH,
        LANG_KO,
        LANG_HU,
        LANG_NL,
        LANG_SV,
        LANG_TR,
        LANG_UK,
        LANG_ZH_TW,
        LANG_PT,
        LANG_PT_BR,
        LANG_EL,
        LANG_IT,
        LANG_HI,
        LANG_PL,
        LANG_CS,
        LANG_HE,
        LANG_CKB,
        LANG_LT,
        LANG_ET,
        LANG_BG,
        LANG_EO,
        LANG_TA,
    };
    Q_ENUM(Language);

    enum CaptureSysKeysMode
    {
        CSK_OFF,
        CSK_FULLSCREEN,
        CSK_ALWAYS,
    };
    Q_ENUM(CaptureSysKeysMode);

    // Changes to the stream settings that have rules between them. A change of resolution,
    // frame rate or YUV 4:4:4 also sets the recommended bitrate while the bitrate is automatic.
    Q_INVOKABLE void setResolution(int width, int height);
    Q_INVOKABLE void setFrameRate(int fps);
    Q_INVOKABLE void setCustomFrameRate(double hz);
    Q_INVOKABLE void setBitrateByHand(int kbps);
    Q_INVOKABLE int recommendedBitrate() const;
    Q_INVOKABLE void useRecommendedBitrate();
    Q_INVOKABLE void setYuv444(bool on);
    Q_INVOKABLE void setUnlockBitrate(bool on);

    // What these setters take: the width and height, a custom frame rate, and the most for the bitrate
    // without and with "unlockBitrate"
    Q_PROPERTY(int minimumDimension READ minimumDimension CONSTANT)
    Q_PROPERTY(int maximumDimension READ maximumDimension CONSTANT)
    Q_PROPERTY(int minimumCustomHz READ minimumCustomHz CONSTANT)
    Q_PROPERTY(int maximumCustomHz READ maximumCustomHz CONSTANT)
    Q_PROPERTY(int bitrateLimitKbps READ bitrateLimitKbps CONSTANT)
    Q_PROPERTY(int unlockedBitrateLimitKbps READ unlockedBitrateLimitKbps CONSTANT)
    static constexpr int minimumDimension() { return 256; }
    static constexpr int maximumDimension() { return 8192; }
    static constexpr int minimumCustomHz() { return 10; }
    static constexpr int maximumCustomHz() { return 500; }
    static constexpr int bitrateLimitKbps() { return 150000; }
    static constexpr int unlockedBitrateLimitKbps() { return 500000; }

    // The entries of StreamChoices for the saved values, and the "value" of the chosen one.
    // Each screen is {"native": size or rect, "safeArea": size or rect, "refreshRate": int}.
    Q_INVOKABLE QVariantList resolutionChoices(const QVariantList& screens, const QSize& decoderMax) const;
    Q_INVOKABLE QVariantList frameRateChoices(const QVariantList& screens) const;
    Q_INVOKABLE QString currentResolutionChoice(const QVariantList& choices) const;
    Q_INVOKABLE QString currentFrameRateChoice(const QVariantList& choices) const;

    // The frame rate to stream with. Only Apollo understands how a fractional one is asked for, so a
    // whole number never counts as one, although older versions stored every custom rate that way.
    bool isFrameRateFractional() const;
    int wholeFrameRate() const;

    // The codec a build starts from
    static VideoCodecConfig defaultCodec(bool legacyMacBuild, bool newInstall);

    // Call at startup, before anything else writes settings: stores the codec a new
    // install starts from. A store that holds anything is left alone.
    static void chooseFirstStartCodec(QSettings& settings, bool legacyMacBuild);

    Q_PROPERTY(int width MEMBER width NOTIFY displayModeChanged)
    Q_PROPERTY(int height MEMBER height NOTIFY displayModeChanged)
    Q_PROPERTY(int fps MEMBER fps NOTIFY displayModeChanged)
    Q_PROPERTY(int bitrateKbps MEMBER bitrateKbps NOTIFY bitrateChanged)
    Q_PROPERTY(bool unlockBitrate MEMBER unlockBitrate NOTIFY unlockBitrateChanged)
    Q_PROPERTY(bool autoAdjustBitrate MEMBER autoAdjustBitrate NOTIFY autoAdjustBitrateChanged)
    Q_PROPERTY(bool enableVsync MEMBER enableVsync NOTIFY enableVsyncChanged)
    Q_PROPERTY(bool gameOptimizations MEMBER gameOptimizations NOTIFY gameOptimizationsChanged)
    Q_PROPERTY(bool playAudioOnHost MEMBER playAudioOnHost NOTIFY playAudioOnHostChanged)
    Q_PROPERTY(bool multiController MEMBER multiController NOTIFY multiControllerChanged)
    Q_PROPERTY(bool enableMdns MEMBER enableMdns NOTIFY enableMdnsChanged)
    Q_PROPERTY(bool quitAppAfter MEMBER quitAppAfter NOTIFY quitAppAfterChanged)
    Q_PROPERTY(bool absoluteMouseMode MEMBER absoluteMouseMode NOTIFY absoluteMouseModeChanged)
    Q_PROPERTY(bool absoluteTouchMode MEMBER absoluteTouchMode NOTIFY absoluteTouchModeChanged)
    Q_PROPERTY(bool framePacing MEMBER framePacing NOTIFY framePacingChanged)
    Q_PROPERTY(bool connectionWarnings MEMBER connectionWarnings NOTIFY connectionWarningsChanged)
    Q_PROPERTY(bool configurationWarnings MEMBER configurationWarnings NOTIFY configurationWarningsChanged)
    Q_PROPERTY(bool richPresence MEMBER richPresence NOTIFY richPresenceChanged)
    Q_PROPERTY(bool gamepadMouse MEMBER gamepadMouse NOTIFY gamepadMouseChanged)
    Q_PROPERTY(bool detectNetworkBlocking MEMBER detectNetworkBlocking NOTIFY detectNetworkBlockingChanged)
    Q_PROPERTY(bool showPerformanceOverlay MEMBER showPerformanceOverlay NOTIFY showPerformanceOverlayChanged)
    Q_PROPERTY(AudioConfig audioConfig MEMBER audioConfig NOTIFY audioConfigChanged)
    Q_PROPERTY(VideoCodecConfig videoCodecConfig MEMBER videoCodecConfig NOTIFY videoCodecConfigChanged)
    Q_PROPERTY(bool enableHdr MEMBER enableHdr NOTIFY enableHdrChanged)
    Q_PROPERTY(bool enableYUV444 MEMBER enableYUV444 NOTIFY enableYUV444Changed)
    Q_PROPERTY(VideoDecoderSelection videoDecoderSelection MEMBER videoDecoderSelection NOTIFY videoDecoderSelectionChanged)
    Q_PROPERTY(WindowMode windowMode MEMBER windowMode NOTIFY windowModeChanged)
    Q_PROPERTY(WindowMode recommendedFullScreenMode MEMBER recommendedFullScreenMode CONSTANT)
    Q_PROPERTY(UIDisplayMode uiDisplayMode MEMBER uiDisplayMode NOTIFY uiDisplayModeChanged)
    Q_PROPERTY(bool swapMouseButtons MEMBER swapMouseButtons NOTIFY mouseButtonsChanged)
    Q_PROPERTY(bool muteOnFocusLoss MEMBER muteOnFocusLoss NOTIFY muteOnFocusLossChanged)
    Q_PROPERTY(bool backgroundGamepad MEMBER backgroundGamepad NOTIFY backgroundGamepadChanged)
    Q_PROPERTY(bool reverseScrollDirection MEMBER reverseScrollDirection NOTIFY reverseScrollDirectionChanged)
    Q_PROPERTY(bool swapFaceButtons MEMBER swapFaceButtons NOTIFY swapFaceButtonsChanged)
    Q_PROPERTY(bool keepAwake MEMBER keepAwake NOTIFY keepAwakeChanged)
    Q_PROPERTY(CaptureSysKeysMode captureSysKeysMode MEMBER captureSysKeysMode NOTIFY captureSysKeysModeChanged)
    Q_PROPERTY(Language language MEMBER language NOTIFY languageChanged)
    // The uuid of the PC the user chose last on the home screen
    Q_PROPERTY(QString lastPc MEMBER lastPc NOTIFY lastPcChanged)
    Q_PROPERTY(RendererBackend rendererBackend MEMBER rendererBackend NOTIFY rendererBackendChanged)
    
    // Artemis client-side streaming enhancements
    Q_PROPERTY(bool useVirtualDisplay MEMBER useVirtualDisplay NOTIFY useVirtualDisplayChanged)
    Q_PROPERTY(bool enableFractionalRefreshRate MEMBER enableFractionalRefreshRate NOTIFY enableFractionalRefreshRateChanged)
    Q_PROPERTY(double customRefreshRate MEMBER customRefreshRate NOTIFY customRefreshRateChanged)
    Q_PROPERTY(bool enableResolutionScaling MEMBER enableResolutionScaling NOTIFY enableResolutionScalingChanged)
    Q_PROPERTY(int resolutionScaleFactor MEMBER resolutionScaleFactor NOTIFY resolutionScaleFactorChanged);
    Q_PROPERTY(bool enableMicrophone MEMBER enableMicrophone NOTIFY enableMicrophoneChanged)
    Q_PROPERTY(QString microphoneDevice MEMBER microphoneDevice NOTIFY microphoneDeviceChanged)
    Q_PROPERTY(QStringList microphoneDevices READ microphoneDevices NOTIFY microphoneDevicesChanged)

    // Whether the saved microphone, which "microphoneDevices" always lists, is absent from the ones
    // found by the last look. Never for "", the system default.
    Q_PROPERTY(bool microphoneDeviceMissing READ microphoneDeviceMissing NOTIFY microphoneDeviceMissingChanged)

    Q_INVOKABLE void refreshMicrophoneDevices();
    QStringList microphoneDevices() const;
    bool microphoneDeviceMissing() const;
    // What refreshMicrophoneDevices() found. Public for the tests, which can't unplug a microphone.
    void setConnectedMicrophones(const QStringList& devices);

    // Live input level of the selected microphone, for the settings page preview.
    // The preview opens its own capture device; it only runs while the settings page is active.
    Q_PROPERTY(double microphoneMonitorLevel READ microphoneMonitorLevel NOTIFY microphoneMonitorLevelChanged)
    Q_PROPERTY(QString microphoneMonitorStatus READ microphoneMonitorStatus NOTIFY microphoneMonitorStatusChanged)
    Q_PROPERTY(bool microphoneMonitorSignalDetected READ microphoneMonitorSignalDetected NOTIFY microphoneMonitorSignalDetectedChanged)
    // The status says why the preview isn't listening to the chosen microphone
    Q_PROPERTY(bool microphoneMonitorProblem READ microphoneMonitorProblem NOTIFY microphoneMonitorProblemChanged)
    Q_INVOKABLE void setMicrophoneMonitorActive(bool active);
    Q_INVOKABLE void refreshMicrophoneMonitor();
    double microphoneMonitorLevel() const;
    QString microphoneMonitorStatus() const;
    bool microphoneMonitorSignalDetected() const;
    bool microphoneMonitorProblem() const;

    Q_INVOKABLE bool retranslate();

    // Directly accessible members for preferences
    int width;
    int height;
    int fps;
    int bitrateKbps;
    bool unlockBitrate;
    bool autoAdjustBitrate;
    bool enableVsync;
    bool gameOptimizations;
    bool playAudioOnHost;
    bool multiController;
    bool enableMdns;
    bool quitAppAfter;
    bool absoluteMouseMode;
    bool absoluteTouchMode;
    bool framePacing;
    bool connectionWarnings;
    bool configurationWarnings;
    bool richPresence;
    bool gamepadMouse;
    bool detectNetworkBlocking;
    bool showPerformanceOverlay;
    bool swapMouseButtons;
    bool muteOnFocusLoss;
    bool backgroundGamepad;
    bool reverseScrollDirection;
    bool swapFaceButtons;
    bool keepAwake;
    int packetSize;
    AudioConfig audioConfig;
    VideoCodecConfig videoCodecConfig;
    bool enableHdr;
    bool enableYUV444;
    VideoDecoderSelection videoDecoderSelection;
    WindowMode windowMode;
    WindowMode recommendedFullScreenMode;
    UIDisplayMode uiDisplayMode;
    Language language;
    CaptureSysKeysMode captureSysKeysMode;
    RendererBackend rendererBackend;
    QString lastPc;
    
    // Artemis client-side streaming enhancements
    bool useVirtualDisplay;
    bool enableFractionalRefreshRate;
    double customRefreshRate;
    bool enableResolutionScaling;
    int resolutionScaleFactor;
    bool enableMicrophone;
    QString microphoneDevice;

signals:
    void displayModeChanged();
    void bitrateChanged();
    void unlockBitrateChanged();
    void autoAdjustBitrateChanged();
    void enableVsyncChanged();
    void gameOptimizationsChanged();
    void playAudioOnHostChanged();
    void multiControllerChanged();
    void unsupportedFpsChanged();
    void enableMdnsChanged();
    void quitAppAfterChanged();
    void absoluteMouseModeChanged();
    void absoluteTouchModeChanged();
    void audioConfigChanged();
    void videoCodecConfigChanged();
    void enableHdrChanged();
    void enableYUV444Changed();
    void videoDecoderSelectionChanged();
    void uiDisplayModeChanged();
    void windowModeChanged();
    void framePacingChanged();
    void connectionWarningsChanged();
    void configurationWarningsChanged();
    void richPresenceChanged();
    void gamepadMouseChanged();
    void detectNetworkBlockingChanged();
    void showPerformanceOverlayChanged();
    void mouseButtonsChanged();
    void muteOnFocusLossChanged();
    void backgroundGamepadChanged();
    void reverseScrollDirectionChanged();
    void swapFaceButtonsChanged();
    void captureSysKeysModeChanged();
    void keepAwakeChanged();
    void languageChanged();
    void rendererBackendChanged();
    void lastPcChanged();
    
    // Artemis client-side streaming enhancement signals
    void useVirtualDisplayChanged();
    void enableFractionalRefreshRateChanged();
    void customRefreshRateChanged();
    void enableResolutionScalingChanged();
    void resolutionScaleFactorChanged();
    void enableMicrophoneChanged();
    void microphoneDeviceChanged();
    void microphoneDevicesChanged();
    void microphoneDeviceMissingChanged();
    void microphoneMonitorProblemChanged();
    void microphoneMonitorLevelChanged();
    void microphoneMonitorStatusChanged();
    void microphoneMonitorSignalDetectedChanged();

private:
    explicit StreamingPreferences(QQmlEngine *qmlEngine);

    QString getSuffixFromLanguage(Language lang);

    int maximumBitrate() const;
    void followRecommendedBitrate();
    void changeBitrate(int kbps);
    void changeAutoAdjustBitrate(bool on);
    void changeFractionalRefreshRate(bool on);

    static void microphoneMonitorCallback(void* userdata, Uint8* stream, int len);
    void listMicrophones();
    bool startMicrophoneMonitor();
    void stopMicrophoneMonitor(const QString& status = QString());
    void processMicrophoneMonitorData(const Uint8* stream, int len);
    void updateMicrophoneMonitorState();
    void setMicrophoneMonitorStatus(const QString& status, bool problem);

    QQmlEngine* m_QmlEngine;
    QStringList m_MicrophoneDevices;
    // As found, without the saved one added. Nothing is missing before the first look.
    QStringList m_ConnectedMicrophones;
    bool m_MicrophonesKnown;

    SDL_AudioDeviceID m_MicrophoneMonitorDeviceId;
    QTimer* m_MicrophoneMonitorTimer;
    std::atomic_int m_PendingMicrophonePeak;
    double m_MicrophoneMonitorLevel;
    QString m_MicrophoneMonitorStatus;
    bool m_MicrophoneMonitorActive;
    bool m_MicrophoneMonitorSignalDetected;
    bool m_MicrophoneMonitorProblem;
    bool m_MicrophoneMonitorOwnsSdlAudio;
};

