#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QSet>
#include <QString>
#include <QVariantMap>

class WaylandShortcuts final : public QObject {
	Q_OBJECT

public:
	explicit WaylandShortcuts(QObject *parent);
	~WaylandShortcuts() override;

	static bool isNativeWayland();
	static bool isWaylandSession();
	void setEnabled(bool enabled);

signals:
	void zoomPressed(bool pressed);
	void toggleFollow();

private slots:
	void response(uint code, const QVariantMap &results, const QDBusMessage &message);
	void activated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp,
		       const QVariantMap &options);
	void deactivated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp,
			 const QVariantMap &options);
	void sessionClosed(const QVariantMap &details);

private:
	void start();
	void stop();
	void request(const QString &method, const QString &token, const QVariantList &arguments);
	void disconnectResponse();
	void fail(const QString &reason);

	QDBusConnection bus;
	QString requestPath;
	QString sessionPath;
	QSet<QString> pressed;
	bool enabled = false;
	bool bound = false;
	uint generation = 0;
};
