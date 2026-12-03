#pragma once

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <obs.hpp>

#include <QObject>
#include <QPointer>
#include <QKeySequence>
#include <QSet>
#include <QSocketNotifier>
#include <QTimer>
#include <QElapsedTimer>
#include <QSize>
#include <QString>
#include <QHash>
#include <atomic>
#include <functional>
#include <mutex>
#include <vector>

#include "capture-mapping.hpp"
#include "focus-zone.hpp"
#include "zoom-animation.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#undef WIN32_LEAN_AND_MEAN
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#elif defined(__linux__)

struct _XDisplay;
#endif

class ZoominatorDialog;
class WaylandShortcuts;
class PointinatorInput;
struct PointinatorFrame;

class ZoominatorController final : public QObject {
	Q_OBJECT

public:
	/* Where the zoom is anchored. Replaces the old `follow_mouse` boolean,
	 * which could only express "canvas centre" or "track the cursor" and had
	 * no way to say "start from the cursor, then hold still". */
	enum class ZoomAnchorMode {
		CanvasCenter,
		CursorStatic,
		CursorFollow,
	};

	/* Upper limit of followEdgeZonePct. At 50 % the inner rectangle would be
	 * empty and the view would move with every cursor movement again. */
	static constexpr int kFollowEdgeZoneMaxPct = 45;

	static QString zoomAnchorModeToString(ZoomAnchorMode mode);
	static ZoomAnchorMode zoomAnchorModeFromString(const QString &value);

	static ZoominatorController &instance();

	void initialize();
	void shutdown();
	void showDialog();
	bool saveSettings();
	void loadSettings();
	void notifySettingsChanged();
	void rebuildRuntimeHooks();
	bool pointinatorInputActive() const;
	void refreshFocusZones();

	QString screenKey;
	QString hotkeySequence;
	QString hotkeyMode;
	QString followToggleHotkeySequence;
	bool waylandShortcutsEnabled = false;
	bool pointinatorInputEnabled = false;

	QString triggerType;
	QString mouseButton;
	bool modCtrl = false;
	bool modAlt = false;
	bool modShift = false;
	bool modWin = false;
	bool modLeftCtrl = false;
	bool modRightCtrl = false;
	bool modLeftAlt = false;
	bool modRightAlt = false;
	bool modLeftShift = false;
	bool modRightShift = false;
	bool modLeftWin = false;
	bool modRightWin = false;

	double zoomFactor = 2.0;
	int penPressureBoostPct = 50;
	std::atomic<bool> penAffectsAnimationDuration{false};
	std::atomic<bool> penAffectsSmoothingSpeed{false};
	bool penAffectsCursorHalo = false;
	double wheelZoomInStep = 0.20;
	double wheelZoomOutStep = 0.20;
	double wheelZoomMinimum = 1.0;
	double wheelZoomMaximum = 5.0;
	int animInMs = 180;
	int animOutMs = 320;
	ZoomAnchorMode zoomAnchor = ZoomAnchorMode::CursorFollow;
	bool followMouseRuntimeEnabled = true;
	double followSpeed = 8.0;
	bool centerCursorUntilEdge = true;
	int edgeOverflowMarginPct = 0;
	/* Outer share of the zoomed view, per side, that makes it pan in follow
	 * mode. 0 follows every cursor movement. */
	int followEdgeZonePct = 0;
	int mouseIdleTimeoutMs = 0;
	bool portraitCover = true;
	bool zoomWithinItemBounds = false;
	bool showCursorMarker = false;
	bool showMarkerWhenNotZoomed = false;
	bool markerOnlyOnClick = true;
	uint32_t markerColor = 0xFFFF0000;
	int markerSize = 26;
	int markerThickness = 4;
	bool debug = false;

	QSet<QString> includedSources;
	bool autoZoom = false;
	std::vector<zoominator::FocusZone> focusZones;
	int focusEditorRow = 0;
	QString focusPreviewCapture;

signals:
	void settingsChanged();
	void pointinatorInputActiveChanged(bool active);

private slots:
	void onTick();

private:
	ZoominatorController();
	~ZoominatorController() override;
	ZoominatorController(const ZoominatorController &) = delete;
	ZoominatorController &operator=(const ZoominatorController &) = delete;

	QString configPath(const char *file = "zoominator.json") const;

	void ensureTicking(bool on);
	void finishFocusZoom();
#if defined(__linux__)
	void tickFocusZone();
#endif
	void startZoomIn();
	void startZoomOut();
	void resetState(bool keepMarkerFlash = false);
	void rebuildTriggersFromSettings();
	void installHooks();
	void uninstallHooks();
	bool needsKeyboardHook() const;
	bool needsMouseHook() const;
	void toggleZoom();
	void beginHoldZoom();
	void onTriggerDown();
	void onTriggerUp();
	void beginWheelZoomGesture();
	void adjustActiveZoomFromWheel(int direction, int steps = 1);
	bool usesWheelZoomGesture() const;
	void finishWheelZoomGesture();
	void toggleFollowMouseRuntime();
	bool triggerMatchesKeyboard(int vk) const;
	bool triggerMatchesMouse(unsigned int msg, unsigned short mouseData) const;
	bool modsMatch() const;

	bool getSelectedScreenRect(int &x, int &y, int &w, int &h) const;
	void enumerateTargetItemsInCurrentScene(std::vector<obs_sceneitem_t *> &items) const;

	bool getCursorPos(int &x, int &y) const;
#if defined(__linux__)
	bool mapPipeWireCursor(obs_scene_t *scene, int &x, int &y, float &sx, float &sy) const;
#endif
	bool mapCursorToScenePixels(int cursorX, int cursorY, float &sx, float &sy, bool &cursorInside) const;

	void captureOriginal(obs_sceneitem_t *item);
	void restoreOriginal(obs_sceneitem_t *item);
	void captureOriginalSceneItems(const std::vector<obs_sceneitem_t *> &items);
	void restoreOriginalSceneItems(const std::vector<obs_sceneitem_t *> &items);
	void restoreOriginalSceneItemsFromState();
	QString markerImagePath() const;
	void ensureMarkerSource();
	obs_sceneitem_t *ensureMarkerItem(obs_scene_t *scene);
	void hideMarkerInScene(obs_scene_t *scene);
	void rebuildMarkerImage();
	void ensureMarkerFilter();
	void applyMarkerOpacity(int opacity255);
	void updateMarkerAppearance();
	void updateMarkerPosition(obs_scene_t *scene, double x, double y, int opacity255, float scale = 1.0f);
	bool captureMarkerClickPosition();
	void flashMarker(obs_source_t *scene, float x, float y);
	void clearMarkerFlash();
	bool isMarkerFlashActive(qint64 nowMs) const;
	int currentMarkerOpacity(qint64 nowMs);
	void applyZoomToScene(double t);
	void followEdgeZoneGoal(double cursorX, double cursorY, double zoom, double canvasW, double canvasH,
				const std::function<bool(obs_sceneitem_t *)> &isLiveItem, double &goalX, double &goalY);
	void applyZoomWithinItemBounds(double z, float fx, float fy, float markerSceneX, float markerSceneY,
				       bool markerHasPoint, const std::function<bool(obs_sceneitem_t *)> &isLiveItem);

	/* Split loop. Frame-critical work runs on OBS's graphics thread via
	 * obs_add_tick_callback so the transform lands exactly once per rendered
	 * frame, at whatever output fps is configured - a free-running Qt timer
	 * beats against the render clock and drops or doubles updates.
	 *
	 * Qt GUI calls (QCursor::pos, QGuiApplication::screens) and the whole
	 * obs_frontend_* API are main-thread only, and saveSettings() does blocking
	 * file IO, so all of that stays on the Qt timer, which publishes an
	 * InputSnapshot for the graphics thread to consume. */
	static void videoTickCallback(void *param, float seconds);
	void videoTick(double seconds);
	void finishZoomOnMainThread();

	struct InputSnapshot {
		bool mapped = false;
		bool inside = false;
		float sceneX = 0.0f;
		float sceneY = 0.0f;
		obs_source_t *sceneRef = nullptr; /* strong ref owned by the snapshot */
	};

	/* Guards input, pending marker placement, and the captured click position
	 * while the video thread calculates the halo's transformed position. */
	std::mutex inputMutex;
	InputSnapshot input;
	bool pendingMarkerVisible = false;
	double pendingMarkerX = 0.0;
	double pendingMarkerY = 0.0;
	bool tickCallbackAdded = false;
	std::atomic<bool> tickingWanted{false};
	std::atomic<bool> pendingFinish{false};

	QTimer tickTimer;
	bool zoomPressed = false;
	bool zoomLatched = false;
	bool zoomAdjustButtonHeld = false;
	bool zoomAdjustedDuringButtonHold = false;
	int wheelDeltaRemainder = 0;
	/* Release-stored by the main thread once capture completes, acquire-loaded
	 * by the graphics thread; that ordering is what makes sceneItems safe to
	 * read there without holding a lock across the transform writes. */
	std::atomic<bool> zoomActive{false};

	zoominator::ZoomAnimation zoomAnimation;
	double renderedZoomFactor = 1.0;
	// Pointinator runs on the main thread. Manual zoom also reads this on the video thread.
	std::atomic<double> penZoomBoost{0.0};
	zoominator::PenZoomEnvelope manualPenBoost;
	double penAnimationRate() const;
	double penSmoothingRate() const;
	std::atomic<int> animDir{0};

	bool followHasPos = false;
	float followX = 0.0f;
	float followY = 0.0f;
	/* Edge zone: centre of the view the follow easing is heading for, in scene
	 * coordinates, and the zoom level it was last worked out at. */
	bool edgeZoneHasPos = false;
	double edgeZoneX = 0.0;
	double edgeZoneY = 0.0;
	double edgeZoneZoom = 1.0;
	bool lastCursorSampleValid = false;
	float lastCursorSampleX = 0.0f;
	float lastCursorSampleY = 0.0f;
	qint64 lastCursorMovementMs = 0;
	bool mouseTrackingIdle = false;

	bool targetHasPos = false;
	double tickDeltaSeconds = 1.0 / 60.0;
	qint64 lastTickMs = 0;
	qint64 lastTransformApplyMs = 0;
	qint64 lastDiagLogMs = 0;
	float lastFollowAnchorX = 0.0f;
	float lastFollowAnchorY = 0.0f;
	bool lastFollowAnchorValid = false;
	float targetX = 0.0f;
	float targetY = 0.0f;

	bool markerClickHasPos = false;
	float markerClickX = 0.0f;
	float markerClickY = 0.0f;
	OBSWeakSource markerClickScene;
	uint32_t markerAppearanceHash = 0;
	int markerCurrentOpacity = -1;
	obs_source_t *markerFilter = nullptr;
	qint64 markerClickFlashStartMs = 0;
	qint64 markerClickFlashHoldUntilMs = 0;
	qint64 markerClickFlashFadeOutEndMs = 0;

	struct OrigState {
		bool valid = false;
		vec2 pos{};
		vec2 scale{};
		float rot = 0.0f;
		uint32_t align = 0;
		obs_bounds_type boundsType = OBS_BOUNDS_NONE;
		uint32_t boundsAlign = 0;
		vec2 bounds{};
		obs_sceneitem_crop crop{};
		vec2 effectivePos{};
		vec2 effectiveScale{};
	};

	struct SceneItemState {
		obs_sceneitem_t *item = nullptr;
		OrigState orig;
		bool normalized = false;
		bool lastAppliedValid = false;
		vec2 lastAppliedPos{};
		vec2 lastAppliedScale{};
	};

	QTimer focusTimer;
	QElapsedTimer focusDwell;
	QElapsedTimer focusFrame;
	OBSSceneItem focusCandidate;
	int focusCandidateZone = -1;
	int focusActiveZone = -1;
	QPointF focusCenter;
	QPoint focusLastCursor;
	qint64 focusIdleMs = 0;
	OBSSceneItem focusItem;
	OBSSource focusScene;
	OBSScene focusItemScene;
	OrigState focusOriginal;
	obs_sceneitem_crop focusLastCrop{};
	QSize focusCaptureSize;
	zoominator::ZoomAnimation focusAnimation;
	zoominator::PenZoomEnvelope focusPenBoost;
	double focusRenderedZoomFactor = 1.0;

	QString sceneItemKey(obs_sceneitem_t *item) const;
	OrigState readSceneItemTransform(obs_sceneitem_t *item) const;
	void applySceneItemTransform(obs_sceneitem_t *item, const OrigState &state);
	void loadRecoveryMap(obs_data_t *data);
	void saveRecoveryMap(obs_data_t *data);
	void loadRecoveryState(obs_data_t *legacySettings);
	void saveRecoveryState();
	void scheduleSettingsSave(int delayMs = 250);
	bool restoreRecoveryItem(obs_sceneitem_t *item);
	void clearZoomRecovery();
	void requestRecoveryRestore();
	static void frontendEventCallback(enum obs_frontend_event event, void *data);

	std::vector<SceneItemState> sceneItems;
	QHash<QString, OrigState> recoveryTransforms;
	QHash<QString, OrigState> pendingRecoveryTransforms;
	bool pendingSettingsSave = false;
	bool shuttingDown = false;
	bool sceneContentBoundsValid = false;
	vec2 sceneContentMin{};
	vec2 sceneContentMax{};

	/* Screen area behind each zoomed capture source, so the cursor can be
	 * mapped through the capture's own position and crop instead of through
	 * the whole selected screen. Built and read on the main thread only. */
	struct CaptureTarget {
		zoominator::CaptureMap map;
		int64_t windowId = 0;
		obs_sceneitem_t *item = nullptr;
	};
	std::vector<CaptureTarget> captureTargets;
	qint64 captureTargetsRefreshMs = 0;
	void buildCaptureTargets();
	void refreshCaptureTargets(qint64 nowMs);

	QPointer<ZoominatorDialog> dialog;
	obs_source_t *markerSource = nullptr;

	int hotkeyVk = 0;
	bool hkValid = false;
	int followToggleHotkeyVk = 0;
	bool followToggleHkValid = false;
	bool followToggleModCtrl = false;
	bool followToggleModAlt = false;
	bool followToggleModShift = false;
	bool followToggleModWin = false;

#ifdef _WIN32
	static LRESULT CALLBACK kb_hook_proc(int nCode, WPARAM wParam, LPARAM lParam);
	static LRESULT CALLBACK mouse_hook_proc(int nCode, WPARAM wParam, LPARAM lParam);

	void *keyboardHook = nullptr;
	void *mouseHook = nullptr;
#elif defined(__APPLE__)
	static CGEventRef eventTapCallback(CGEventTapProxy proxy, CGEventType type, CGEventRef event, void *refcon);
	CFMachPortRef eventTap = nullptr;
	CFRunLoopSourceRef runLoopSource = nullptr;
#elif defined(__linux__)
	_XDisplay *xiDisplay = nullptr;
	int xiOpcode = 0;
	WaylandShortcuts *waylandShortcuts = nullptr;
	PointinatorInput *pointinatorInput = nullptr;
	QString pointinatorHeldButton;
	QTimer pointinatorHoldTimer;
	bool pointinatorHoldStarted = false;
	QString pointinatorTriggerButton() const;
	void startPointinatorHold();
	bool pointinatorPenDown = false;
	uint pointinatorPenPressure = 0;
	void updatePenZoomBoost();
	void flashPointinatorMarker();
	bool hasPenPressure() const;
	bool updatePenHalo(obs_source_t *sceneSource);
	void clearPenHalo();
	OBSWeakSource penHaloScene;
	QElapsedTimer penHaloFrame;
	QPointF penHaloPosition;
	double penHaloPressure = 0.0;
	void processPointinatorFrame(const PointinatorFrame &frame);
	void releasePointinatorHold();
	QElapsedTimer pointinatorLogTimer;
	QSocketNotifier *xiNotifier = nullptr;
	bool linuxWheelZoomGrabInstalled = false;
	void processXInput2Events();
#endif
};
