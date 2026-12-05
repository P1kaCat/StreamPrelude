// SPDX-License-Identifier: GPL-2.0-or-later
#include "ui/prelude_dock.hpp"

#include <cmath>
#include <algorithm>

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTime>
#include <QTimeEdit>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <obs-frontend-api.h>
#include <obs-module.h>

#include "core/countdown_format.hpp"
#include "obs/frontend_bridge.hpp"
#include "obs/plugin_context.hpp"
#include "ui/color_button.hpp"

namespace sp::ui {

using obsbridge::PluginContext;

namespace {

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

std::string toStd(const QString &s)
{
	return s.toUtf8().toStdString();
}

QString fromStd(const std::string &s)
{
	return QString::fromUtf8(s.c_str());
}

QWidget *scrollable(QWidget *content)
{
	auto *area = new QScrollArea();
	area->setWidgetResizable(true);
	area->setFrameShape(QFrame::NoFrame);
	area->setWidget(content);
	return area;
}

QSlider *percentSlider()
{
	auto *s = new QSlider(Qt::Horizontal);
	s->setRange(0, 100);
	return s;
}

QString stateText(State s)
{
	switch (s) {
	case State::Idle:
		return T("State.Idle");
	case State::Preloading:
		return T("State.Preloading");
	case State::Ready:
		return T("State.Ready");
	case State::IntroRunning:
		return T("State.IntroRunning");
	case State::IntroPaused:
		return T("State.IntroPaused");
	case State::TransitionToOvertime:
		return T("State.TransitionToOvertime");
	case State::OvertimeRunning:
		return T("State.OvertimeRunning");
	case State::TransitionToLive:
		return T("State.TransitionToLive");
	case State::Completed:
		return T("State.Completed");
	case State::Error:
		return T("State.Error");
	}
	return {};
}

template<typename E> void addItems(QComboBox *c, std::initializer_list<std::pair<const char *, E>> items)
{
	for (const auto &[key, value] : items)
		c->addItem(T(key), static_cast<int>(value));
}

template<typename E> void selectData(QComboBox *c, E value)
{
	const int i = c->findData(static_cast<int>(value));
	c->setCurrentIndex(i < 0 ? 0 : i);
}

template<typename E> E currentData(const QComboBox *c)
{
	return static_cast<E>(c->currentData().toInt());
}

void selectText(QComboBox *c, const std::string &text)
{
	const QString t = fromStd(text);
	int i = c->findText(t);
	if (i < 0 && !t.isEmpty()) {
		c->addItem(t);
		i = c->count() - 1;
	}
	c->setCurrentIndex(i < 0 ? 0 : i);
}

} // namespace

// ------------------------------------------------------------ construct ---

PreludeDock::PreludeDock(QWidget *parent) : QWidget(parent)
{
	setObjectName("StreamPreludeDock");
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(4, 4, 4, 4);
	root->setSpacing(6);

	root->addWidget(buildControlSection());
	root->addWidget(buildProfileBar());

	auto *tabs = new QTabWidget(this);
	tabs->setDocumentMode(true);
	tabs->addTab(scrollable(buildIntroTab()), T("Dock.Tab.Intro"));
	tabs->addTab(scrollable(buildOvertimeTab()), T("Dock.Tab.Overtime"));
	tabs->addTab(scrollable(buildCountdownTab()), T("Dock.Tab.Countdown"));
	tabs->addTab(scrollable(buildAudioTab()), T("Dock.Tab.Audio"));
	tabs->addTab(scrollable(buildTransitionsTab()), T("Dock.Tab.Transitions"));
	tabs->addTab(scrollable(buildAutomationTab()), T("Dock.Tab.Automation"));
	root->addWidget(tabs, 1);

	commitTimer_ = new QTimer(this);
	commitTimer_->setSingleShot(true);
	commitTimer_->setInterval(400);
	connect(commitTimer_, &QTimer::timeout, this, &PreludeDock::commitNow);

	// Display refresh only: the countdown itself is computed by the
	// controller from a monotonic reference, never from this timer.
	statusTimer_ = new QTimer(this);
	statusTimer_->setInterval(100);
	connect(statusTimer_, &QTimer::timeout, this, &PreludeDock::refreshStatus);
	statusTimer_->start();

	refreshSceneLists();
	reloadProfiles();
	refreshStatus();
}

PreludeDock::~PreludeDock()
{
	if (commitTimer_ && commitTimer_->isActive())
		commitNow();
}

QWidget *PreludeDock::buildControlSection()
{
	auto *box = new QWidget(this);
	auto *v = new QVBoxLayout(box);
	v->setContentsMargins(0, 0, 0, 0);

	auto *top = new QHBoxLayout();
	stateLabel_ = new QLabel(box);
	QFont sf = stateLabel_->font();
	sf.setBold(true);
	stateLabel_->setFont(sf);
	profileLabel_ = new QLabel(box);
	profileLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	top->addWidget(stateLabel_);
	top->addStretch(1);
	top->addWidget(profileLabel_);
	v->addLayout(top);

	auto *timeRow = new QHBoxLayout();
	countdownLabel_ = new QLabel("00:00", box);
	QFont cf = countdownLabel_->font();
	cf.setPointSizeF(cf.pointSizeF() * 2.4);
	cf.setBold(true);
	countdownLabel_->setFont(cf);
	overtimeLabel_ = new QLabel(box);
	timeRow->addWidget(countdownLabel_);
	timeRow->addStretch(1);
	timeRow->addWidget(overtimeLabel_);
	v->addLayout(timeRow);

	progress_ = new QProgressBar(box);
	progress_->setRange(0, 1000);
	progress_->setTextVisible(false);
	progress_->setMaximumHeight(6);
	v->addWidget(progress_);

	mediaLabel_ = new QLabel(box);
	mediaLabel_->setWordWrap(true);
	decodeLabel_ = new QLabel(box);
	decodeLabel_->setWordWrap(true);
	audioLabel_ = new QLabel(box);
	audioLabel_->setWordWrap(true);
	messageLabel_ = new QLabel(box);
	messageLabel_->setWordWrap(true);
	messageLabel_->setVisible(false);
	v->addWidget(mediaLabel_);
	v->addWidget(decodeLabel_);
	v->addWidget(audioLabel_);
	v->addWidget(messageLabel_);

	auto mk = [&](const char *key, Event ev) {
		auto *b = new QPushButton(T(key), box);
		connect(b, &QPushButton::clicked, this, [ev] {
			auto *ctx = PluginContext::instance();
			if (!ctx)
				return;
			if (ev == Event::Start)
				ctx->startManual(); // no trigger guard; a refusal is shown by refresh
			else
				ctx->controller().dispatch(ev);
		});
		return b;
	};
	btnStart_ = mk("Dock.Start", Event::Start);
	btnPause_ = mk("Dock.Pause", Event::Pause);
	btnResume_ = mk("Dock.Resume", Event::Resume);
	btnReset_ = mk("Dock.Reset", Event::Reset);
	btnSkip_ = mk("Dock.SkipToOvertime", Event::SkipToOvertime);
	btnLive_ = mk("Dock.GoLive", Event::GoLive);
	btnStop_ = mk("Dock.Stop", Event::Stop);
	QFont lf = btnLive_->font();
	lf.setBold(true);
	btnLive_->setFont(lf);
	btnPreview_ = new QPushButton(T("Dock.Preview"), box);
	btnPreview_->setToolTip(T("Dock.Preview.Tooltip"));
	connect(btnPreview_, &QPushButton::clicked, this, [] { obsbridge::openPreviewProjector(); });

	auto *row1 = new QHBoxLayout();
	row1->addWidget(btnStart_);
	row1->addWidget(btnPause_);
	row1->addWidget(btnResume_);
	row1->addWidget(btnReset_);
	auto *row2 = new QHBoxLayout();
	row2->addWidget(btnSkip_);
	row2->addWidget(btnLive_);
	row2->addWidget(btnStop_);
	row2->addWidget(btnPreview_);
	v->addLayout(row1);
	v->addLayout(row2);
	return box;
}

QWidget *PreludeDock::buildProfileBar()
{
	auto *bar = new QWidget(this);
	auto *h = new QHBoxLayout(bar);
	h->setContentsMargins(0, 0, 0, 0);
	h->addWidget(new QLabel(T("Dock.Profile"), bar));
	profileCombo_ = new QComboBox(bar);
	profileCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	connect(profileCombo_, &QComboBox::activated, this, &PreludeDock::onProfileSelected);
	h->addWidget(profileCombo_, 1);

	profileMenu_ = new QToolButton(bar);
	profileMenu_->setText(QStringLiteral("…"));
	profileMenu_->setPopupMode(QToolButton::InstantPopup);
	auto *menu = new QMenu(profileMenu_);
	menu->addAction(T("Profile.New"), this, &PreludeDock::profileNew);
	menu->addAction(T("Profile.Rename"), this, &PreludeDock::profileRename);
	menu->addAction(T("Profile.Duplicate"), this, &PreludeDock::profileDuplicate);
	menu->addAction(T("Profile.Delete"), this, &PreludeDock::profileDelete);
	menu->addSeparator();
	menu->addAction(T("Profile.Import"), this, &PreludeDock::profileImport);
	menu->addAction(T("Profile.Export"), this, &PreludeDock::profileExport);
	profileMenu_->setMenu(menu);
	h->addWidget(profileMenu_);
	return bar;
}

QLineEdit *PreludeDock::makePathRow(QWidget *parent, QWidget *&rowOut, const QString &filter)
{
	auto *row = new QWidget(parent);
	auto *h = new QHBoxLayout(row);
	h->setContentsMargins(0, 0, 0, 0);
	auto *edit = new QLineEdit(row);
	auto *browse = new QPushButton(T("Dock.Browse"), row);
	h->addWidget(edit, 1);
	h->addWidget(browse);
	connect(browse, &QPushButton::clicked, this, [this, edit, filter] {
		const QString start = edit->text().isEmpty() ? QString() : QFileInfo(edit->text()).absolutePath();
		const QString f = QFileDialog::getOpenFileName(this, T("Dock.Browse"), start, filter);
		if (!f.isEmpty()) {
			edit->setText(f);
			onEdited();
		}
	});
	connect(edit, &QLineEdit::editingFinished, this, &PreludeDock::onEdited);
	rowOut = row;
	return edit;
}

QWidget *PreludeDock::buildIntroTab()
{
	auto *w = new QWidget();
	auto *f = new QFormLayout(w);
	const QString videoFilter = T("Filter.Video") + " (*.mp4 *.mkv *.mov *.webm *.m4v *.ts *.flv);;" +
				    T("Filter.All") + " (*.*)";

	duration_ = new QTimeEdit(w);
	duration_->setDisplayFormat("HH:mm:ss");
	duration_->setMinimumTime(QTime(0, 0, 1));
	connect(duration_, &QTimeEdit::timeChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Dock.Duration"), duration_);

	QWidget *row = nullptr;
	introPath_ = makePathRow(w, row, videoFilter);
	f->addRow(T("Dock.IntroVideo"), row);

	durationPolicy_ = new QComboBox(w);
	addItems<DurationPolicy>(durationPolicy_, {{"Policy.StopAtEnd", DurationPolicy::StopAtEnd},
						   {"Policy.LoopVideo", DurationPolicy::LoopVideo},
						   {"Policy.FreezeLastFrame", DurationPolicy::FreezeLastFrame},
						   {"Policy.MatchVideo", DurationPolicy::MatchVideoDuration},
						   {"Policy.AdaptSpeed", DurationPolicy::AdaptSpeed}});
	connect(durationPolicy_, &QComboBox::currentIndexChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Dock.DurationPolicy"), durationPolicy_);

	mediaInfo_ = new QLabel(w);
	mediaInfo_->setWordWrap(true);
	f->addRow(mediaInfo_);

	destScene_ = new QComboBox(w);
	connect(destScene_, &QComboBox::currentIndexChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Dock.DestinationScene"), destScene_);

	hwDecode_ = new QCheckBox(T("Dock.HardwareDecoding"), w);
	connect(hwDecode_, &QCheckBox::toggled, this, &PreludeDock::onEdited);
	f->addRow(hwDecode_);
	return w;
}

QWidget *PreludeDock::buildOvertimeTab()
{
	auto *w = new QWidget();
	auto *f = new QFormLayout(w);
	overtimeMode_ = new QComboBox(w);
	addItems<OvertimeMode>(overtimeMode_, {{"Overtime.Mode.VideoLoop", OvertimeMode::VideoLoop},
					       {"Overtime.Mode.Image", OvertimeMode::StaticImage},
					       {"Overtime.Mode.Color", OvertimeMode::SolidColor},
					       {"Overtime.Mode.LastFrame", OvertimeMode::LastIntroFrame},
					       {"Overtime.Mode.Source", OvertimeMode::ExistingSource}});
	connect(overtimeMode_, &QComboBox::currentIndexChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Overtime.Mode"), overtimeMode_);

	QWidget *row = nullptr;
	overtimeVideo_ = makePathRow(w, row, T("Filter.Video") + " (*.mp4 *.mkv *.mov *.webm *.m4v);;" +
						     T("Filter.All") + " (*.*)");
	f->addRow(T("Overtime.Video"), row);
	overtimeImage_ = makePathRow(w, row, T("Filter.Image") + " (*.png *.jpg *.jpeg *.bmp *.gif *.webp);;" +
						     T("Filter.All") + " (*.*)");
	f->addRow(T("Overtime.Image"), row);
	overtimeColor_ = new ColorButton(w);
	connect(overtimeColor_, &ColorButton::colorChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Overtime.Color"), overtimeColor_);
	overtimeSource_ = new QComboBox(w);
	connect(overtimeSource_, &QComboBox::currentIndexChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Overtime.Source"), overtimeSource_);

	overtimeDisplay_ = new QComboBox(w);
	addItems<OvertimeDisplay>(overtimeDisplay_, {{"Overtime.Display.Hide", OvertimeDisplay::Hide},
						     {"Overtime.Display.KeepZero", OvertimeDisplay::KeepZero},
						     {"Overtime.Display.Text", OvertimeDisplay::CustomText},
						     {"Overtime.Display.Elapsed", OvertimeDisplay::ElapsedOvertime},
						     {"Overtime.Display.Waiting", OvertimeDisplay::WaitingAnimation}});
	connect(overtimeDisplay_, &QComboBox::currentIndexChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Overtime.Display"), overtimeDisplay_);
	overtimeText_ = new QLineEdit(w);
	overtimeText_->setPlaceholderText(T("Overtime.Text.Placeholder"));
	connect(overtimeText_, &QLineEdit::editingFinished, this, &PreludeDock::onEdited);
	f->addRow(T("Overtime.Text"), overtimeText_);
	return w;
}

QWidget *PreludeDock::buildCountdownTab()
{
	auto *w = new QWidget();
	auto *f = new QFormLayout(w);
	auto edited = [this] { onEdited(); };

	cdEnabled_ = new QCheckBox(T("Countdown.Enabled"), w);
	connect(cdEnabled_, &QCheckBox::toggled, this, edited);
	f->addRow(cdEnabled_);
	cdFormat_ = new QComboBox(w);
	addItems<CountdownFormat>(cdFormat_, {{"Countdown.Format.MMSS", CountdownFormat::MinutesSeconds},
					      {"Countdown.Format.HHMMSS", CountdownFormat::HoursMinutesSeconds},
					      {"Countdown.Format.Verbose", CountdownFormat::Verbose},
					      {"Countdown.Format.Seconds", CountdownFormat::SecondsOnly}});
	connect(cdFormat_, &QComboBox::currentIndexChanged, this, edited);
	f->addRow(T("Countdown.Format"), cdFormat_);

	styleTargetCombo_ = new QComboBox(w);
	styleTargetCombo_->addItem(T("Countdown.StyleTarget.Countdown"));
	styleTargetCombo_->addItem(T("Countdown.StyleTarget.Overtime"));
	connect(styleTargetCombo_, &QComboBox::currentIndexChanged, this, [this](int idx) {
		// Save edits of the previous target, then show the new one.
		if (!loading_)
			readUiIntoProfile(working_);
		styleTarget_ = idx;
		loading_ = true;
		loadStyle(styleTarget_ == 0 ? working_.countdownSettings.style : working_.overtime.textStyle);
		loading_ = false;
	});
	f->addRow(T("Countdown.StyleTarget"), styleTargetCombo_);

	font_ = new QFontComboBox(w);
	connect(font_, &QFontComboBox::currentFontChanged, this, edited);
	f->addRow(T("Style.Font"), font_);
	fontSize_ = new QSpinBox(w);
	fontSize_->setRange(8, 1024);
	connect(fontSize_, &QSpinBox::valueChanged, this, edited);
	f->addRow(T("Style.Size"), fontSize_);
	auto *weight = new QWidget(w);
	auto *wh = new QHBoxLayout(weight);
	wh->setContentsMargins(0, 0, 0, 0);
	bold_ = new QCheckBox(T("Style.Bold"), weight);
	italic_ = new QCheckBox(T("Style.Italic"), weight);
	wh->addWidget(bold_);
	wh->addWidget(italic_);
	wh->addStretch(1);
	connect(bold_, &QCheckBox::toggled, this, edited);
	connect(italic_, &QCheckBox::toggled, this, edited);
	f->addRow(T("Style.Weight"), weight);
	textColor_ = new ColorButton(w);
	connect(textColor_, &ColorButton::colorChanged, this, edited);
	f->addRow(T("Style.Color"), textColor_);
	opacity_ = percentSlider();
	connect(opacity_, &QSlider::valueChanged, this, edited);
	f->addRow(T("Style.Opacity"), opacity_);

	outline_ = new QCheckBox(T("Style.Outline"), w);
	outlineSize_ = new QSpinBox(w);
	outlineSize_->setRange(1, 20);
	outlineColor_ = new ColorButton(w);
	auto *ol = new QWidget(w);
	auto *olh = new QHBoxLayout(ol);
	olh->setContentsMargins(0, 0, 0, 0);
	olh->addWidget(outline_);
	olh->addWidget(outlineSize_);
	olh->addWidget(outlineColor_);
	connect(outline_, &QCheckBox::toggled, this, edited);
	connect(outlineSize_, &QSpinBox::valueChanged, this, edited);
	connect(outlineColor_, &ColorButton::colorChanged, this, edited);
	f->addRow(ol);

	shadow_ = new QCheckBox(T("Style.Shadow"), w);
	shadowX_ = new QSpinBox(w);
	shadowY_ = new QSpinBox(w);
	shadowX_->setRange(-100, 100);
	shadowY_->setRange(-100, 100);
	shadowColor_ = new ColorButton(w);
	auto *sh = new QWidget(w);
	auto *shh = new QHBoxLayout(sh);
	shh->setContentsMargins(0, 0, 0, 0);
	shh->addWidget(shadow_);
	shh->addWidget(shadowX_);
	shh->addWidget(shadowY_);
	shh->addWidget(shadowColor_);
	connect(shadow_, &QCheckBox::toggled, this, edited);
	connect(shadowX_, &QSpinBox::valueChanged, this, edited);
	connect(shadowY_, &QSpinBox::valueChanged, this, edited);
	connect(shadowColor_, &ColorButton::colorChanged, this, edited);
	f->addRow(sh);

	gradient_ = new QCheckBox(T("Style.Gradient"), w);
	gradientColor_ = new ColorButton(w);
	auto *gr = new QWidget(w);
	auto *grh = new QHBoxLayout(gr);
	grh->setContentsMargins(0, 0, 0, 0);
	grh->addWidget(gradient_);
	grh->addWidget(gradientColor_);
	grh->addStretch(1);
	connect(gradient_, &QCheckBox::toggled, this, edited);
	connect(gradientColor_, &ColorButton::colorChanged, this, edited);
	f->addRow(gr);

	align_ = new QComboBox(w);
	addItems<TextAlign>(align_, {{"Style.Align.Left", TextAlign::Left},
				     {"Style.Align.Center", TextAlign::Center},
				     {"Style.Align.Right", TextAlign::Right}});
	connect(align_, &QComboBox::currentIndexChanged, this, edited);
	f->addRow(T("Style.Align"), align_);

	auto dspin = [&](double lo, double hi, double step) {
		auto *d = new QDoubleSpinBox(w);
		d->setRange(lo, hi);
		d->setSingleStep(step);
		d->setDecimals(3);
		connect(d, &QDoubleSpinBox::valueChanged, this, edited);
		return d;
	};
	posX_ = dspin(0.0, 1.0, 0.01);
	posY_ = dspin(0.0, 1.0, 0.01);
	scale_ = dspin(0.05, 20.0, 0.05);
	f->addRow(T("Style.PositionX"), posX_);
	f->addRow(T("Style.PositionY"), posY_);
	f->addRow(T("Style.Scale"), scale_);
	marginX_ = new QSpinBox(w);
	marginY_ = new QSpinBox(w);
	marginX_->setRange(-4000, 4000);
	marginY_->setRange(-4000, 4000);
	connect(marginX_, &QSpinBox::valueChanged, this, edited);
	connect(marginY_, &QSpinBox::valueChanged, this, edited);
	f->addRow(T("Style.MarginX"), marginX_);
	f->addRow(T("Style.MarginY"), marginY_);

	animFade_ = new QCheckBox(T("Anim.FadeIn"), w);
	animPulse_ = new QCheckBox(T("Anim.Pulse"), w);
	animTick_ = new QCheckBox(T("Anim.Tick"), w);
	animFinal_ = new QCheckBox(T("Anim.FinalColor"), w);
	for (auto *c : {animFade_, animPulse_, animTick_, animFinal_}) {
		connect(c, &QCheckBox::toggled, this, edited);
		f->addRow(c);
	}
	finalSeconds_ = new QSpinBox(w);
	finalSeconds_->setRange(1, 3600);
	connect(finalSeconds_, &QSpinBox::valueChanged, this, edited);
	f->addRow(T("Anim.FinalSeconds"), finalSeconds_);
	finalColor_ = new ColorButton(w);
	connect(finalColor_, &ColorButton::colorChanged, this, edited);
	f->addRow(T("Anim.FinalColorValue"), finalColor_);
	return w;
}

QWidget *PreludeDock::buildAudioTab()
{
	auto *w = new QWidget();
	auto *f = new QFormLayout(w);
	audioMode_ = new QComboBox(w);
	addItems<AudioSourceMode>(audioMode_, {{"Audio.Mode.Video", AudioSourceMode::VideoAudio},
					       {"Audio.Mode.Music", AudioSourceMode::ExternalMusic},
					       {"Audio.Mode.Mix", AudioSourceMode::Mix},
					       {"Audio.Mode.Silent", AudioSourceMode::Silent}});
	connect(audioMode_, &QComboBox::currentIndexChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Audio.Mode"), audioMode_);
	QWidget *row = nullptr;
	musicPath_ = makePathRow(w, row, T("Filter.Audio") + " (*.mp3 *.ogg *.opus *.flac *.wav *.m4a *.aac);;" +
						 T("Filter.All") + " (*.*)");
	f->addRow(T("Audio.Music"), row);
	volIntro_ = percentSlider();
	volOvertime_ = percentSlider();
	volMusic_ = percentSlider();
	volMaster_ = percentSlider();
	for (auto *s : {volIntro_, volOvertime_, volMusic_, volMaster_})
		connect(s, &QSlider::valueChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Audio.IntroVolume"), volIntro_);
	f->addRow(T("Audio.OvertimeVolume"), volOvertime_);
	f->addRow(T("Audio.MusicVolume"), volMusic_);
	f->addRow(T("Audio.MasterVolume"), volMaster_);
	mute_ = new QCheckBox(T("Audio.Mute"), w);
	connect(mute_, &QCheckBox::toggled, this, &PreludeDock::onEdited);
	f->addRow(mute_);
	monitor_ = new QCheckBox(T("Audio.Monitor"), w);
	connect(monitor_, &QCheckBox::toggled, this, &PreludeDock::onEdited);
	f->addRow(monitor_);
	cutOnLive_ = new QCheckBox(T("Audio.CutOnLive"), w);
	connect(cutOnLive_, &QCheckBox::toggled, this, &PreludeDock::onEdited);
	f->addRow(cutOnLive_);
	fadeIn_ = new QSpinBox(w);
	fadeOut_ = new QSpinBox(w);
	crossfade_ = new QSpinBox(w);
	for (auto *s : {fadeIn_, fadeOut_, crossfade_}) {
		s->setRange(0, 30000);
		s->setSingleStep(100);
		s->setSuffix(" ms");
		connect(s, &QSpinBox::valueChanged, this, &PreludeDock::onEdited);
	}
	f->addRow(T("Audio.FadeIn"), fadeIn_);
	f->addRow(T("Audio.FadeOut"), fadeOut_);
	f->addRow(T("Audio.Crossfade"), crossfade_);
	auto *note = new QLabel(T("Audio.Note"), w);
	note->setWordWrap(true);
	f->addRow(note);
	return w;
}

QWidget *PreludeDock::buildTransitionsTab()
{
	auto *w = new QWidget();
	auto *f = new QFormLayout(w);
	toOvertime_ = new QComboBox(w);
	addItems<VisualTransition>(toOvertime_, {{"Transition.Cut", VisualTransition::Cut},
						 {"Transition.Fade", VisualTransition::Fade},
						 {"Transition.FadeToBlack", VisualTransition::FadeToBlack},
						 {"Transition.Crossfade", VisualTransition::Crossfade}});
	toOvertimeMs_ = new QSpinBox(w);
	toLive_ = new QComboBox(w);
	addItems<LiveTransition>(toLive_, {{"Transition.ObsCurrent", LiveTransition::ObsCurrent},
					   {"Transition.Cut", LiveTransition::Cut},
					   {"Transition.Fade", LiveTransition::Fade},
					   {"Transition.FadeToBlack", LiveTransition::FadeToBlack}});
	toLiveMs_ = new QSpinBox(w);
	for (auto *s : {toOvertimeMs_, toLiveMs_}) {
		s->setRange(0, 20000);
		s->setSingleStep(100);
		s->setSuffix(" ms");
		connect(s, &QSpinBox::valueChanged, this, &PreludeDock::onEdited);
	}
	connect(toOvertime_, &QComboBox::currentIndexChanged, this, &PreludeDock::onEdited);
	connect(toLive_, &QComboBox::currentIndexChanged, this, &PreludeDock::onEdited);
	f->addRow(T("Transition.ToOvertime"), toOvertime_);
	f->addRow(T("Transition.Duration"), toOvertimeMs_);
	f->addRow(T("Transition.ToLive"), toLive_);
	f->addRow(T("Transition.Duration"), toLiveMs_);
	return w;
}

QWidget *PreludeDock::buildAutomationTab()
{
	auto *w = new QWidget();
	auto *f = new QFormLayout(w);
	trigStream_ = new QCheckBox(T("Trigger.StreamStart"), w);
	trigScene_ = new QCheckBox(T("Trigger.IntroScene"), w);
	introScene_ = new QComboBox(w);
	trigSource_ = new QCheckBox(T("Trigger.SourceActivated"), w);
	trigStudio_ = new QCheckBox(T("Trigger.StudioProgramOnly"), w);
	autoLive_ = new QCheckBox(T("Trigger.AutoGoLive"), w);
	autoLiveDelay_ = new QSpinBox(w);
	autoLiveDelay_->setRange(0, 86400);
	autoLiveDelay_->setSuffix(" s");
	for (auto *c : {trigStream_, trigScene_, trigSource_, trigStudio_, autoLive_})
		connect(c, &QCheckBox::toggled, this, &PreludeDock::onEdited);
	connect(introScene_, &QComboBox::currentIndexChanged, this, &PreludeDock::onEdited);
	connect(autoLiveDelay_, &QSpinBox::valueChanged, this, &PreludeDock::onEdited);
	f->addRow(trigStream_);
	f->addRow(trigScene_);
	f->addRow(T("Trigger.IntroSceneName"), introScene_);
	f->addRow(trigSource_);
	f->addRow(trigStudio_);
	f->addRow(autoLive_);
	f->addRow(T("Trigger.AutoGoLiveDelay"), autoLiveDelay_);
	auto *note = new QLabel(T("Trigger.Note"), w);
	note->setWordWrap(true);
	f->addRow(note);
	return w;
}

// -------------------------------------------------------------- status ---

void PreludeDock::refreshStatus()
{
	auto *ctx = PluginContext::instance();
	if (!ctx)
		return;
	const Snapshot s = ctx->controller().snapshot();
	const auto &fmt = s.profile.countdownSettings.format;
	const UnitLabels units{obs_module_text("Units.Hours"), obs_module_text("Units.Minutes"),
			       obs_module_text("Units.Seconds")};

	stateLabel_->setText(stateText(s.state));
	profileLabel_->setText(fromStd(s.profile.name) +
			       (s.profileChangePending ? QStringLiteral(" ") + T("Dock.PendingProfile") : QString()));
	countdownLabel_->setText(fromStd(formatRemaining(s.remaining, fmt, units)));
	overtimeLabel_->setText(s.inOvertimePhase ? T("Dock.Overtime") + QStringLiteral(" ") +
							    fromStd(formatOvertime(s.overtimeElapsed, fmt, units))
						  : QString());
	progress_->setValue(static_cast<int>(s.introProgress * 1000.0));

	const auto stats = ctx->stats();
	decodeLabel_->setText(
		T(s.profile.hardwareDecoding ? "Dock.Decode.HardwareRequested" : "Dock.Decode.Software") +
		QStringLiteral(" · ") +
		T("Dock.Stats").arg(stats.overtimeLoops).arg(stats.overtimeStallTicks).arg(stats.introResyncs));

	// Audio activity: what each layer really delivers to libobs.
	auto layerAudio = [&](const char *name, int presence, float peak, float gain) {
		QString st;
		if (presence == 2)
			st = T("Dock.Audio.NoTrack");
		else if (presence == 1)
			st = QStringLiteral("%1 dB").arg(peak > 0.00001f ? 20.0 * std::log10(peak) : -100.0, 0, 'f', 0) +
			     (gain <= 0.0f ? QStringLiteral(" (") + T("Dock.Audio.Silent") + QStringLiteral(")") : QString());
		else
			st = QStringLiteral("—");
		return T(name) + QStringLiteral(" ") + st;
	};
	audioLabel_->setText(T("Dock.Audio") + QStringLiteral(": ") +
			     layerAudio("Dock.Audio.Intro", stats.introAudio, stats.introPeak, stats.outputGainIntro) +
			     QStringLiteral(" · ") +
			     layerAudio("Dock.Audio.Overtime", stats.overtimeAudio, stats.overtimePeak,
					stats.outputGainOvertime) +
			     QStringLiteral(" · ") +
			     layerAudio("Dock.Audio.Music", stats.musicAudio, stats.musicPeak, stats.outputGainMusic));

	QString msg;
	if (!s.errorKey.empty())
		msg = T(s.errorKey.c_str()) + (s.errorDetail.empty() ? QString() : QStringLiteral(" — ") + fromStd(s.errorDetail));
	else if (!s.warningKey.empty())
		msg = T(s.warningKey.c_str()) +
		      (s.warningDetail.empty() ? QString() : QStringLiteral(" — ") + fromStd(s.warningDetail));
	if (msg.isEmpty()) {
		const auto block = ctx->lastStartBlock();
		if (!block.errorKey.empty())
			msg = T("Error.CannotStart") + QStringLiteral(" ") + T(block.errorKey.c_str()) +
			      (block.detail.empty() ? QString() : QStringLiteral(" — ") + fromStd(block.detail));
	}
	messageLabel_->setVisible(!msg.isEmpty());
	messageLabel_->setText(msg);

	const State st = s.state;
	btnStart_->setEnabled(st == State::Idle || st == State::Ready || st == State::Completed || st == State::Error);
	btnPause_->setEnabled(st == State::IntroRunning);
	btnResume_->setEnabled(st == State::IntroPaused);
	btnReset_->setEnabled(st != State::Idle);
	btnSkip_->setEnabled(st == State::Ready || st == State::IntroRunning || st == State::IntroPaused);
	btnLive_->setEnabled(st == State::Ready || st == State::IntroRunning || st == State::IntroPaused ||
			     st == State::TransitionToOvertime || st == State::OvertimeRunning);
	btnStop_->setEnabled(st != State::Idle);

	if (++sceneRefreshCounter_ >= 30 || mediaLabel_->text().isEmpty()) { // every ~3 s
		// Drop a stale "cannot start" message once the cause is fixed.
		if (!ctx->lastStartBlock().errorKey.empty() && ctx->checkStart().errorKey.empty())
			ctx->clearStartBlock();
		sceneRefreshCounter_ = 0;
		refreshSceneLists();
		updateMediaInfo();
		const bool introOk = s.profile.introVideoPath.empty() || obsbridge::fileExistsUtf8(s.profile.introVideoPath);
		const bool overtimeOk = s.profile.overtime.mode != OvertimeMode::VideoLoop ||
					obsbridge::fileExistsUtf8(s.profile.overtime.videoPath);
		mediaLabel_->setText(T("Dock.Media") + QStringLiteral(": ") + T(introOk ? "Dock.Media.IntroOk" : "Dock.Media.IntroMissing") +
				     QStringLiteral(" · ") + T(overtimeOk ? "Dock.Media.OvertimeOk" : "Dock.Media.OvertimeMissing"));
	}
}

void PreludeDock::refreshSceneLists()
{
	auto refill = [this](QComboBox *c, const std::vector<std::string> &names, bool allowEmpty) {
		if (c->view() && c->view()->isVisible())
			return; // never rebuild an open popup
		QStringList items;
		if (allowEmpty)
			items << QString();
		for (const auto &n : names)
			items << fromStd(n);
		QStringList current;
		for (int i = 0; i < c->count(); ++i)
			current << c->itemText(i);
		if (current == items)
			return;
		const QString keep = c->currentText();
		const bool wasLoading = loading_;
		loading_ = true;
		c->clear();
		c->addItems(items);
		const int i = c->findText(keep);
		if (i >= 0)
			c->setCurrentIndex(i);
		else if (!keep.isEmpty()) {
			c->addItem(keep); // keep showing a missing (deleted) scene
			c->setCurrentIndex(c->count() - 1);
		}
		loading_ = wasLoading;
	};
	const auto scenes = obsbridge::sceneNames();
	refill(destScene_, scenes, true);
	refill(introScene_, scenes, true);
	refill(overtimeSource_, obsbridge::sourceNamesForOvertime(), true);
}

void PreludeDock::updateMediaInfo()
{
	auto *ctx = PluginContext::instance();
	if (!ctx || !mediaInfo_)
		return;
	const std::string path = toStd(introPath_->text());
	if (path.empty()) {
		mediaInfo_->setText(T("Media.NoFile"));
		return;
	}
	if (!obsbridge::fileExistsUtf8(path)) {
		mediaInfo_->setText(T("Media.Missing"));
		return;
	}
	const Nanos d = ctx->knownVideoDuration(path);
	if (d <= 0) {
		mediaInfo_->setText(T("Media.DurationUnknown"));
		return;
	}
	const Nanos cd = msToNs(QTime(0, 0).msecsTo(duration_->time()));
	const auto plan = resolvePlayback(cd, d, currentData<DurationPolicy>(durationPolicy_));
	QString text = T("Media.Duration").arg(fromStd(formatSeconds((d + kNsPerSec / 2) / kNsPerSec,
								      CountdownFormat::HoursMinutesSeconds)));
	text += QStringLiteral("\n") + T(plan.durationsMatch ? "Media.DurationsMatch" : "Media.DurationsDiffer");
	if (plan.speedClamped)
		text += QStringLiteral("\n") + T("Media.SpeedClamped");
	mediaInfo_->setText(text);
}

// ------------------------------------------------------------- profiles ---

void PreludeDock::reloadProfiles()
{
	auto *ctx = PluginContext::instance();
	if (!ctx)
		return;
	std::vector<std::string> names;
	Profile active;
	ctx->withProfiles([&](ProfileStore &s) {
		for (const auto &p : s.profiles())
			names.push_back(p.name);
		active = s.active();
	});
	loading_ = true;
	profileCombo_->clear();
	for (const auto &n : names)
		profileCombo_->addItem(fromStd(n));
	profileCombo_->setCurrentText(fromStd(active.name));
	loading_ = false;
	loadProfileIntoUi(active);
}

void PreludeDock::onProfileSelected(int index)
{
	auto *ctx = PluginContext::instance();
	if (!ctx || loading_ || index < 0)
		return;
	if (commitTimer_->isActive()) {
		commitTimer_->stop();
		commitNow();
	}
	const std::string name = toStd(profileCombo_->itemText(index));
	ctx->withProfiles([&](ProfileStore &s) { s.setActive(name); });
	ctx->applyActiveProfile();
	ctx->saveConfig();
	reloadProfiles();
}

void PreludeDock::onEdited()
{
	if (loading_)
		return;
	readUiIntoProfile(working_);
	commitTimer_->start();
	updateMediaInfo();
}

void PreludeDock::commitNow()
{
	auto *ctx = PluginContext::instance();
	if (!ctx)
		return;
	readUiIntoProfile(working_);
	ctx->withProfiles([&](ProfileStore &s) { s.update(working_); });
	ctx->applyActiveProfile();
	ctx->saveConfig();
}

void PreludeDock::showProfileError(int code)
{
	const auto key = profileErrorKey(static_cast<ProfileError>(code));
	QMessageBox::warning(this, T("StreamPrelude"), T(std::string(key).c_str()));
}

void PreludeDock::profileNew()
{
	bool ok = false;
	const QString name = QInputDialog::getText(this, T("Profile.New"), T("Profile.Name"), QLineEdit::Normal,
						   QString(), &ok);
	if (!ok)
		return;
	auto *ctx = PluginContext::instance();
	const ProfileError e = ctx->withProfiles([&](ProfileStore &s) {
		const ProfileError r = s.create(toStd(name));
		if (r == ProfileError::None)
			s.setActive(toStd(name.trimmed()));
		return r;
	});
	if (e != ProfileError::None)
		return showProfileError(static_cast<int>(e));
	ctx->applyActiveProfile();
	ctx->saveConfig();
	reloadProfiles();
}

void PreludeDock::profileRename()
{
	auto *ctx = PluginContext::instance();
	const QString current = fromStd(ctx->withProfiles([](ProfileStore &s) { return s.activeName(); }));
	bool ok = false;
	const QString name =
		QInputDialog::getText(this, T("Profile.Rename"), T("Profile.Name"), QLineEdit::Normal, current, &ok);
	if (!ok)
		return;
	commitNow();
	const ProfileError e = ctx->withProfiles([&](ProfileStore &s) { return s.rename(toStd(current), toStd(name)); });
	if (e != ProfileError::None)
		return showProfileError(static_cast<int>(e));
	ctx->applyActiveProfile();
	ctx->saveConfig();
	reloadProfiles();
}

void PreludeDock::profileDuplicate()
{
	auto *ctx = PluginContext::instance();
	commitNow();
	const ProfileError e = ctx->withProfiles([&](ProfileStore &s) {
		const std::string from = s.activeName();
		const std::string to = s.uniqueName(from);
		const ProfileError r = s.duplicate(from, to);
		if (r == ProfileError::None)
			s.setActive(to);
		return r;
	});
	if (e != ProfileError::None)
		return showProfileError(static_cast<int>(e));
	ctx->applyActiveProfile();
	ctx->saveConfig();
	reloadProfiles();
}

void PreludeDock::profileDelete()
{
	auto *ctx = PluginContext::instance();
	const QString current = fromStd(ctx->withProfiles([](ProfileStore &s) { return s.activeName(); }));
	if (QMessageBox::question(this, T("Profile.Delete"), T("Profile.DeleteConfirm").arg(current)) !=
	    QMessageBox::Yes)
		return;
	commitTimer_->stop();
	const ProfileError e = ctx->withProfiles([&](ProfileStore &s) { return s.remove(toStd(current)); });
	if (e != ProfileError::None)
		return showProfileError(static_cast<int>(e));
	ctx->applyActiveProfile();
	ctx->saveConfig();
	reloadProfiles();
}

void PreludeDock::profileImport()
{
	const QString file = QFileDialog::getOpenFileName(this, T("Profile.Import"), QString(),
							  T("Filter.Profile") + " (*.json)");
	if (file.isEmpty())
		return;
	auto *ctx = PluginContext::instance();
	std::string imported;
	const ProfileError e = ctx->withProfiles([&](ProfileStore &s) {
		const ProfileError r = s.importProfile(obsbridge::pathFromUtf8(toStd(file)), &imported);
		if (r == ProfileError::None)
			s.setActive(imported);
		return r;
	});
	if (e != ProfileError::None)
		return showProfileError(static_cast<int>(e));
	ctx->applyActiveProfile();
	ctx->saveConfig();
	reloadProfiles();
}

void PreludeDock::profileExport()
{
	auto *ctx = PluginContext::instance();
	commitNow();
	const QString current = fromStd(ctx->withProfiles([](ProfileStore &s) { return s.activeName(); }));
	const QString file = QFileDialog::getSaveFileName(this, T("Profile.Export"), current + ".json",
							  T("Filter.Profile") + " (*.json)");
	if (file.isEmpty())
		return;
	const ProfileError e = ctx->withProfiles([&](ProfileStore &s) {
		return s.exportProfile(toStd(current), obsbridge::pathFromUtf8(toStd(file)));
	});
	if (e != ProfileError::None)
		showProfileError(static_cast<int>(e));
}

// ---------------------------------------------------------- ui <-> model ---

void PreludeDock::loadStyle(const TextStyle &s)
{
	font_->setCurrentFont(QFont(fromStd(s.fontFamily)));
	fontSize_->setValue(s.fontSize);
	bold_->setChecked(s.bold);
	italic_->setChecked(s.italic);
	textColor_->setArgb(s.color.argb);
	opacity_->setValue(static_cast<int>(s.opacity * 100.0 + 0.5));
	outline_->setChecked(s.outline);
	outlineSize_->setValue(s.outlineSize);
	outlineColor_->setArgb(s.outlineColor.argb);
	shadow_->setChecked(s.shadow);
	shadowX_->setValue(s.shadowOffsetX);
	shadowY_->setValue(s.shadowOffsetY);
	shadowColor_->setArgb(s.shadowColor.argb);
	gradient_->setChecked(s.gradient);
	gradientColor_->setArgb(s.gradientColor.argb);
	selectData(align_, s.align);
	posX_->setValue(s.positionX);
	posY_->setValue(s.positionY);
	scale_->setValue(s.scale);
	marginX_->setValue(s.marginX);
	marginY_->setValue(s.marginY);
}

void PreludeDock::readStyle(TextStyle &s) const
{
	s.fontFamily = toStd(font_->currentFont().family());
	s.fontSize = fontSize_->value();
	s.bold = bold_->isChecked();
	s.italic = italic_->isChecked();
	s.color.argb = textColor_->argb();
	s.opacity = opacity_->value() / 100.0;
	s.outline = outline_->isChecked();
	s.outlineSize = outlineSize_->value();
	s.outlineColor.argb = outlineColor_->argb();
	s.shadow = shadow_->isChecked();
	s.shadowOffsetX = shadowX_->value();
	s.shadowOffsetY = shadowY_->value();
	s.shadowColor.argb = shadowColor_->argb();
	s.gradient = gradient_->isChecked();
	s.gradientColor.argb = gradientColor_->argb();
	s.align = currentData<TextAlign>(align_);
	s.positionX = posX_->value();
	s.positionY = posY_->value();
	s.scale = scale_->value();
	s.marginX = marginX_->value();
	s.marginY = marginY_->value();
}

void PreludeDock::loadProfileIntoUi(const Profile &p)
{
	loading_ = true;
	working_ = p;
	const qint64 secs = p.countdown / kNsPerSec;
	duration_->setTime(QTime(0, 0).addSecs(static_cast<int>(std::min<qint64>(secs, 86399))));
	introPath_->setText(fromStd(p.introVideoPath));
	selectData(durationPolicy_, p.durationPolicy);
	selectText(destScene_, p.destinationScene);
	hwDecode_->setChecked(p.hardwareDecoding);

	selectData(overtimeMode_, p.overtime.mode);
	overtimeVideo_->setText(fromStd(p.overtime.videoPath));
	overtimeImage_->setText(fromStd(p.overtime.imagePath));
	overtimeColor_->setArgb(p.overtime.color.argb);
	selectText(overtimeSource_, p.overtime.sourceName);
	selectData(overtimeDisplay_, p.overtime.display);
	overtimeText_->setText(fromStd(p.overtime.customText));

	cdEnabled_->setChecked(p.countdownSettings.enabled);
	selectData(cdFormat_, p.countdownSettings.format);
	loadStyle(styleTarget_ == 0 ? p.countdownSettings.style : p.overtime.textStyle);
	const auto &a = p.countdownSettings.animation;
	animFade_->setChecked(a.fadeIn);
	animPulse_->setChecked(a.pulse);
	animTick_->setChecked(a.tickBounce);
	animFinal_->setChecked(a.finalColorChange);
	finalSeconds_->setValue(a.finalSeconds);
	finalColor_->setArgb(a.finalColor.argb);

	selectData(audioMode_, p.audio.mode);
	musicPath_->setText(fromStd(p.audio.musicPath));
	volIntro_->setValue(static_cast<int>(p.audio.introVolume * 100 + 0.5));
	volOvertime_->setValue(static_cast<int>(p.audio.overtimeVolume * 100 + 0.5));
	volMusic_->setValue(static_cast<int>(p.audio.musicVolume * 100 + 0.5));
	volMaster_->setValue(static_cast<int>(p.audio.masterVolume * 100 + 0.5));
	mute_->setChecked(p.audio.muted);
	fadeIn_->setValue(static_cast<int>(nsToMs(p.audio.fadeIn)));
	fadeOut_->setValue(static_cast<int>(nsToMs(p.audio.fadeOut)));
	crossfade_->setValue(static_cast<int>(nsToMs(p.audio.crossfade)));
	monitor_->setChecked(p.audio.monitor);
	cutOnLive_->setChecked(p.audio.cutOnGoLive);

	selectData(toOvertime_, p.transitions.toOvertime);
	toOvertimeMs_->setValue(static_cast<int>(nsToMs(p.transitions.toOvertimeDuration)));
	selectData(toLive_, p.transitions.toLive);
	toLiveMs_->setValue(static_cast<int>(nsToMs(p.transitions.toLiveDuration)));

	trigStream_->setChecked(p.triggers.onStreamStart);
	trigScene_->setChecked(p.triggers.onIntroSceneActivated);
	selectText(introScene_, p.triggers.introSceneName);
	trigSource_->setChecked(p.triggers.onSourceActivated);
	trigStudio_->setChecked(p.triggers.studioModeTriggerOnProgram);
	autoLive_->setChecked(p.triggers.autoGoLiveAfterOvertime);
	autoLiveDelay_->setValue(static_cast<int>(p.triggers.autoGoLiveDelay / kNsPerSec));
	loading_ = false;
	updateMediaInfo();
}

void PreludeDock::readUiIntoProfile(Profile &p) const
{
	p.countdown = msToNs(QTime(0, 0).msecsTo(duration_->time()));
	p.introVideoPath = toStd(introPath_->text().trimmed());
	p.durationPolicy = currentData<DurationPolicy>(durationPolicy_);
	p.destinationScene = toStd(destScene_->currentText());
	p.hardwareDecoding = hwDecode_->isChecked();

	p.overtime.mode = currentData<OvertimeMode>(overtimeMode_);
	p.overtime.videoPath = toStd(overtimeVideo_->text().trimmed());
	p.overtime.imagePath = toStd(overtimeImage_->text().trimmed());
	p.overtime.color.argb = overtimeColor_->argb();
	p.overtime.sourceName = toStd(overtimeSource_->currentText());
	p.overtime.display = currentData<OvertimeDisplay>(overtimeDisplay_);
	p.overtime.customText = toStd(overtimeText_->text());

	p.countdownSettings.enabled = cdEnabled_->isChecked();
	p.countdownSettings.format = currentData<CountdownFormat>(cdFormat_);
	readStyle(styleTarget_ == 0 ? p.countdownSettings.style : p.overtime.textStyle);
	auto &a = p.countdownSettings.animation;
	a.fadeIn = animFade_->isChecked();
	a.pulse = animPulse_->isChecked();
	a.tickBounce = animTick_->isChecked();
	a.finalColorChange = animFinal_->isChecked();
	a.finalSeconds = finalSeconds_->value();
	a.finalColor.argb = finalColor_->argb();

	p.audio.mode = currentData<AudioSourceMode>(audioMode_);
	p.audio.musicPath = toStd(musicPath_->text().trimmed());
	p.audio.introVolume = volIntro_->value() / 100.0;
	p.audio.overtimeVolume = volOvertime_->value() / 100.0;
	p.audio.musicVolume = volMusic_->value() / 100.0;
	p.audio.masterVolume = volMaster_->value() / 100.0;
	p.audio.muted = mute_->isChecked();
	p.audio.fadeIn = msToNs(fadeIn_->value());
	p.audio.fadeOut = msToNs(fadeOut_->value());
	p.audio.crossfade = msToNs(crossfade_->value());
	p.audio.monitor = monitor_->isChecked();
	p.audio.cutOnGoLive = cutOnLive_->isChecked();

	p.transitions.toOvertime = currentData<VisualTransition>(toOvertime_);
	p.transitions.toOvertimeDuration = msToNs(toOvertimeMs_->value());
	p.transitions.toLive = currentData<LiveTransition>(toLive_);
	p.transitions.toLiveDuration = msToNs(toLiveMs_->value());

	p.triggers.onStreamStart = trigStream_->isChecked();
	p.triggers.onIntroSceneActivated = trigScene_->isChecked();
	p.triggers.introSceneName = toStd(introScene_->currentText());
	p.triggers.onSourceActivated = trigSource_->isChecked();
	p.triggers.studioModeTriggerOnProgram = trigStudio_->isChecked();
	p.triggers.autoGoLiveAfterOvertime = autoLive_->isChecked();
	p.triggers.autoGoLiveDelay = secToNs(autoLiveDelay_->value());
}

// ------------------------------------------------------------ register ---

void registerDock()
{
	auto *main = static_cast<QWidget *>(obs_frontend_get_main_window());
	auto *dock = new PreludeDock(main);
	if (!obs_frontend_add_dock_by_id("streamprelude-dock", obs_module_text("StreamPrelude"), dock))
		delete dock;
}

} // namespace sp::ui
