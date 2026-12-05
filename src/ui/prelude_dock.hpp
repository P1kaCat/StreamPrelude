// SPDX-License-Identifier: GPL-2.0-or-later
// StreamPrelude - native Qt 6 dock: live control + profile configuration.
#pragma once

#include <QPointer>
#include <QWidget>

#include "core/settings.hpp"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSlider;
class QSpinBox;
class QTabWidget;
class QTimeEdit;
class QTimer;
class QToolButton;

namespace sp::ui {

class ColorButton;

class PreludeDock : public QWidget {
	Q_OBJECT

public:
	explicit PreludeDock(QWidget *parent = nullptr);
	~PreludeDock() override;

private slots:
	void refreshStatus();
	void onProfileSelected(int index);
	void onEdited();
	void commitNow();

private:
	QWidget *buildControlSection();
	QWidget *buildProfileBar();
	QWidget *buildIntroTab();
	QWidget *buildOvertimeTab();
	QWidget *buildCountdownTab();
	QWidget *buildAudioTab();
	QWidget *buildTransitionsTab();
	QWidget *buildAutomationTab();

	void reloadProfiles();
	void loadProfileIntoUi(const Profile &p);
	void readUiIntoProfile(Profile &p) const;
	void loadStyle(const TextStyle &s);
	void readStyle(TextStyle &s) const;
	void refreshSceneLists();
	void updateMediaInfo();
	void showProfileError(int errorCode);

	void profileNew();
	void profileRename();
	void profileDuplicate();
	void profileDelete();
	void profileImport();
	void profileExport();

	QLineEdit *makePathRow(QWidget *parent, QWidget *&rowOut, const QString &filter);

	bool loading_ = false;
	Profile working_{};
	int styleTarget_ = 0; // 0 countdown style, 1 overtime text style
	QTimer *statusTimer_ = nullptr;
	QTimer *commitTimer_ = nullptr;
	int listenerId_ = 0;
	int sceneRefreshCounter_ = 0;

	// Control
	QLabel *stateLabel_ = nullptr;
	QLabel *countdownLabel_ = nullptr;
	QLabel *overtimeLabel_ = nullptr;
	QProgressBar *progress_ = nullptr;
	QLabel *profileLabel_ = nullptr;
	QLabel *mediaLabel_ = nullptr;
	QLabel *decodeLabel_ = nullptr;
	QLabel *audioLabel_ = nullptr;
	QLabel *messageLabel_ = nullptr;
	QPushButton *btnStart_ = nullptr, *btnPause_ = nullptr, *btnResume_ = nullptr, *btnReset_ = nullptr,
		    *btnSkip_ = nullptr, *btnLive_ = nullptr, *btnStop_ = nullptr, *btnPreview_ = nullptr;

	// Profile bar
	QComboBox *profileCombo_ = nullptr;
	QToolButton *profileMenu_ = nullptr;

	// Intro
	QTimeEdit *duration_ = nullptr;
	QLineEdit *introPath_ = nullptr;
	QComboBox *durationPolicy_ = nullptr;
	QComboBox *destScene_ = nullptr;
	QCheckBox *hwDecode_ = nullptr;
	QLabel *mediaInfo_ = nullptr;

	// Overtime
	QComboBox *overtimeMode_ = nullptr;
	QLineEdit *overtimeVideo_ = nullptr;
	QLineEdit *overtimeImage_ = nullptr;
	ColorButton *overtimeColor_ = nullptr;
	QComboBox *overtimeSource_ = nullptr;
	QComboBox *overtimeDisplay_ = nullptr;
	QLineEdit *overtimeText_ = nullptr;

	// Countdown
	QCheckBox *cdEnabled_ = nullptr;
	QComboBox *cdFormat_ = nullptr;
	QComboBox *styleTargetCombo_ = nullptr;
	QFontComboBox *font_ = nullptr;
	QSpinBox *fontSize_ = nullptr;
	QCheckBox *bold_ = nullptr, *italic_ = nullptr;
	ColorButton *textColor_ = nullptr;
	QSlider *opacity_ = nullptr;
	QCheckBox *outline_ = nullptr;
	QSpinBox *outlineSize_ = nullptr;
	ColorButton *outlineColor_ = nullptr;
	QCheckBox *shadow_ = nullptr;
	QSpinBox *shadowX_ = nullptr, *shadowY_ = nullptr;
	ColorButton *shadowColor_ = nullptr;
	QCheckBox *gradient_ = nullptr;
	ColorButton *gradientColor_ = nullptr;
	QComboBox *align_ = nullptr;
	QDoubleSpinBox *posX_ = nullptr, *posY_ = nullptr, *scale_ = nullptr;
	QSpinBox *marginX_ = nullptr, *marginY_ = nullptr;
	QCheckBox *animFade_ = nullptr, *animPulse_ = nullptr, *animTick_ = nullptr, *animFinal_ = nullptr;
	QSpinBox *finalSeconds_ = nullptr;
	ColorButton *finalColor_ = nullptr;

	// Audio
	QComboBox *audioMode_ = nullptr;
	QLineEdit *musicPath_ = nullptr;
	QSlider *volIntro_ = nullptr, *volOvertime_ = nullptr, *volMusic_ = nullptr, *volMaster_ = nullptr;
	QCheckBox *mute_ = nullptr;
	QSpinBox *fadeIn_ = nullptr, *fadeOut_ = nullptr, *crossfade_ = nullptr;
	QCheckBox *monitor_ = nullptr, *cutOnLive_ = nullptr;

	// Transitions
	QComboBox *toOvertime_ = nullptr;
	QSpinBox *toOvertimeMs_ = nullptr;
	QComboBox *toLive_ = nullptr;
	QSpinBox *toLiveMs_ = nullptr;

	// Automation
	QCheckBox *trigStream_ = nullptr, *trigScene_ = nullptr, *trigSource_ = nullptr, *trigStudio_ = nullptr,
		  *autoLive_ = nullptr;
	QComboBox *introScene_ = nullptr;
	QSpinBox *autoLiveDelay_ = nullptr;
};

// Creates and registers the dock with the OBS main window.
void registerDock();

} // namespace sp::ui
