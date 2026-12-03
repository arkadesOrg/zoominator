#pragma once

#include <QWidget>
#include <QStringList>

#include <vector>

#include "focus-zone.hpp"

class CapturePreview;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QListWidget;
class QPushButton;
class QSpinBox;

class FocusZonesWidget final : public QWidget {
public:
	explicit FocusZonesWidget(QWidget *parent = nullptr);

	void setCaptures(const QStringList &names);
	void load(bool enabled, const std::vector<zoominator::FocusZone> &zones, int row, const QString &capture);
	int selectedZoneIndex() const;
	QString editingCapture() const;
	bool autoZoomEnabled() const;
	const std::vector<zoominator::FocusZone> &zones() const { return focusZones; }
	void stopPreview();
	void commitEdits();

private:
	struct AxisControls {
		QDoubleSpinBox *start;
		QDoubleSpinBox *end;
		QSpinBox *pixels;
	};

	void refreshCaptures(const QString &preferred);
	void scopeSharedZones(const QStringList &targets);
	void refreshList(int row);
	void loadRow(int row);
	zoominator::FocusZone *editedZone();
	void refreshPreview();

	QCheckBox *enabled = nullptr;
	QComboBox *captureSelector = nullptr;
	QListWidget *list = nullptr;
	QWidget *editor = nullptr;
	QPushButton *add = nullptr;
	QPushButton *remove = nullptr;
	QPushButton *moveUp = nullptr;
	QPushButton *moveDown = nullptr;
	CapturePreview *preview = nullptr;
	AxisControls horizontal{};
	AxisControls vertical{};
	bool loading = false;
	QStringList knownCaptures;
	std::vector<zoominator::FocusZone> focusZones;
	std::vector<size_t> visibleZones;
};
