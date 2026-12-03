#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QVariantMap>

#include <optional>

class QDBusServiceWatcher;

struct PointinatorFrame {
	enum class Device { Mouse, Pen };
	struct Button {
		QString name;
		bool pressed;
	};

	Device device;
	qulonglong timestampUs;
	QString output;
	QPointF position;
	std::optional<Button> button;
	std::optional<bool> tipDown;
	std::optional<uint> pressure;
};

class PointinatorInput final : public QObject {
	Q_OBJECT

public:
	explicit PointinatorInput(QObject *parent);
	~PointinatorInput() override;

	void setEnabled(bool enabled);
	bool isActive() const;

signals:
	void frameReceived(const PointinatorFrame &frame);
	void activeChanged(bool active);

private slots:
	void ownerChanged(const QString &service, const QString &oldOwner, const QString &newOwner);
	void inputFrame(qulonglong timestampUs, const QString &output, double x, double y, const QVariantMap &changes,
			const QDBusMessage &message);

private:
	void setActive(bool active);
	void stop();
	void stopSession();
	void startSession(const QString &owner);

	QDBusConnection bus;
	QDBusServiceWatcher *watcher = nullptr;
	QString owner;
	QString sessionPath;
	qulonglong lastTimestampUs = 0;
	uint generation = 0;
	bool active = false;
};
