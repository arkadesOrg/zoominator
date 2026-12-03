#include "wayland-shortcuts.hpp"

#include <obs-module.h>

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QGuiApplication>
#include <QUuid>

namespace {

const QString service = QStringLiteral("org.freedesktop.portal.Desktop");
const QString desktopPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString shortcuts = QStringLiteral("org.freedesktop.portal.GlobalShortcuts");
const QString requests = QStringLiteral("org.freedesktop.portal.Request");
const QString sessions = QStringLiteral("org.freedesktop.portal.Session");
const QString connectionName = QStringLiteral("zoominator-global-shortcuts");
const QString zoomId = QStringLiteral("zoominator-zoom");
const QString followId = QStringLiteral("zoominator-follow");

struct Shortcut {
	QString id;
	QVariantMap properties;
};

QDBusArgument &operator<<(QDBusArgument &argument, const Shortcut &shortcut)
{
	argument.beginStructure();
	argument << shortcut.id << shortcut.properties;
	argument.endStructure();
	return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, Shortcut &shortcut)
{
	argument.beginStructure();
	argument >> shortcut.id >> shortcut.properties;
	argument.endStructure();
	return argument;
}

QString token()
{
	return QStringLiteral("zoom_") + QUuid::createUuid().toString(QUuid::Id128);
}

} // namespace

Q_DECLARE_METATYPE(Shortcut)

WaylandShortcuts::WaylandShortcuts(QObject *parent) : QObject(parent), bus(connectionName)
{
	qDBusRegisterMetaType<Shortcut>();
	qDBusRegisterMetaType<QList<Shortcut>>();
}

WaylandShortcuts::~WaylandShortcuts()
{
	stop();
}

bool WaylandShortcuts::isNativeWayland()
{
	return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"), Qt::CaseInsensitive);
}

bool WaylandShortcuts::isWaylandSession()
{
	return isNativeWayland() || qEnvironmentVariable("XDG_SESSION_TYPE").compare(QStringLiteral("wayland"),
										    Qt::CaseInsensitive) == 0;
}

void WaylandShortcuts::setEnabled(bool on)
{
	if (enabled == on && (!on || bus.isConnected()))
		return;
	enabled = on;
	if (on)
		start();
	else
		stop();
}

void WaylandShortcuts::start()
{
	bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName);
	if (!bus.isConnected()) {
		fail(QStringLiteral("session D-Bus is unavailable"));
		return;
	}

	const auto createSession = [this]() {
		const QString requestToken = token();
		request(QStringLiteral("CreateSession"), requestToken,
			{QVariantMap{{QStringLiteral("handle_token"), requestToken},
				     {QStringLiteral("session_handle_token"), token()}}});
	};

	// Register OBS on this dedicated connection. Older portals can infer the app ID,
	// and sandboxes already supply it.
	if (QFileInfo::exists(QStringLiteral("/.flatpak-info"))) {
		createSession();
		return;
	}

	QString appId = QGuiApplication::desktopFileName();
	if (appId.endsWith(QStringLiteral(".desktop")))
		appId.chop(8);
	if (!appId.contains(QLatin1Char('.')))
		appId = QStringLiteral("com.obsproject.Studio");

	auto message = QDBusMessage::createMethodCall(service, desktopPath,
						      QStringLiteral("org.freedesktop.host.portal.Registry"),
						      QStringLiteral("Register"));
	message << appId << QVariantMap{};
	const uint attempt = generation;
	auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
	connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, attempt, createSession](auto *reply) {
		reply->deleteLater();
		if (attempt == generation)
			createSession();
	});
}

void WaylandShortcuts::request(const QString &method, const QString &requestToken, const QVariantList &arguments)
{
	QString sender = bus.baseService().mid(1);
	sender.replace(QLatin1Char('.'), QLatin1Char('_'));
	requestPath = desktopPath + QStringLiteral("/request/") + sender + QLatin1Char('/') + requestToken;
	if (!bus.connect(service, requestPath, requests, QStringLiteral("Response"), this,
			 SLOT(response(uint,QVariantMap,QDBusMessage)))) {
		fail(QStringLiteral("could not subscribe to the portal response"));
		return;
	}

	auto message = QDBusMessage::createMethodCall(service, desktopPath, shortcuts, method);
	message.setArguments(arguments);
	const uint attempt = generation;
	auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
	connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, attempt, method](auto *finished) {
		QDBusPendingReply<QDBusObjectPath> reply = *finished;
		finished->deleteLater();
		if (attempt == generation && reply.isError())
			fail(method + QStringLiteral(": ") + reply.error().message());
	});
}

void WaylandShortcuts::response(uint code, const QVariantMap &results, const QDBusMessage &message)
{
	if (message.path() != requestPath)
		return;
	disconnectResponse();
	if (code != 0) {
		fail(QStringLiteral("the portal request was declined or cancelled"));
		return;
	}

	if (!sessionPath.isEmpty()) {
		const auto assigned = qdbus_cast<QList<Shortcut>>(results.value(QStringLiteral("shortcuts")));
		bound = !assigned.isEmpty();
		if (!bound) {
			fail(QStringLiteral("the portal returned no shortcuts"));
			return;
		}

		for (const auto &shortcut : assigned) {
			const QString trigger =
				shortcut.properties.value(QStringLiteral("trigger_description")).toString();
			blog(LOG_INFO, "[Zoominator] Wayland shortcut %s: %s", shortcut.id.toUtf8().constData(),
			     trigger.isEmpty() ? "(no trigger reported)" : trigger.toUtf8().constData());
		}
		return;
	}

	sessionPath = results.value(QStringLiteral("session_handle")).toString();
	if (!sessionPath.startsWith(QLatin1Char('/')) ||
	    !bus.connect(service, sessionPath, sessions, QStringLiteral("Closed"), this,
			 SLOT(sessionClosed(QVariantMap))) ||
	    !bus.connect(service, desktopPath, shortcuts, QStringLiteral("Activated"), this,
			 SLOT(activated(QDBusObjectPath,QString,qulonglong,QVariantMap))) ||
	    !bus.connect(service, desktopPath, shortcuts, QStringLiteral("Deactivated"), this,
			 SLOT(deactivated(QDBusObjectPath,QString,qulonglong,QVariantMap)))) {
		fail(QStringLiteral("could not subscribe to the shortcut session"));
		return;
	}

	const QList<Shortcut> actions{
		{zoomId,
		 {{QStringLiteral("description"), QString::fromUtf8(obs_module_text("Wayland.Shortcut.Zoom"))},
		  {QStringLiteral("preferred_trigger"), QStringLiteral("CTRL+SHIFT+F9")}}},
		{followId,
		 {{QStringLiteral("description"), QString::fromUtf8(obs_module_text("Wayland.Shortcut.Follow"))},
		  {QStringLiteral("preferred_trigger"), QStringLiteral("CTRL+SHIFT+F10")}}},
	};
	const QString requestToken = token();
	request(QStringLiteral("BindShortcuts"), requestToken,
		{QVariant::fromValue(QDBusObjectPath(sessionPath)), QVariant::fromValue(actions), QString(),
		 QVariantMap{{QStringLiteral("handle_token"), requestToken}}});
}

void WaylandShortcuts::activated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &)
{
	if (!bound || session.path() != sessionPath || pressed.contains(id))
		return;

	if (id == zoomId) {
		pressed.insert(id);
		emit zoomPressed(true);
	} else if (id == followId) {
		pressed.insert(id);
		emit toggleFollow();
	}
}

void WaylandShortcuts::deactivated(const QDBusObjectPath &session, const QString &id, qulonglong, const QVariantMap &)
{
	if (bound && session.path() == sessionPath && pressed.remove(id) && id == zoomId)
		emit zoomPressed(false);
}

void WaylandShortcuts::sessionClosed(const QVariantMap &)
{
	stop();
}

void WaylandShortcuts::disconnectResponse()
{
	if (requestPath.isEmpty())
		return;
	bus.disconnect(service, requestPath, requests, QStringLiteral("Response"), this,
		       SLOT(response(uint,QVariantMap,QDBusMessage)));
	requestPath.clear();
}

void WaylandShortcuts::stop()
{
	++generation;
	bound = false;
	if (pressed.remove(zoomId))
		emit zoomPressed(false);
	pressed.clear();
	disconnectResponse();
	if (bus.isConnected()) {
		if (!sessionPath.isEmpty()) {
			bus.disconnect(service, sessionPath, sessions, QStringLiteral("Closed"), this,
				       SLOT(sessionClosed(QVariantMap)));
			bus.disconnect(service, desktopPath, shortcuts, QStringLiteral("Activated"), this,
				       SLOT(activated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
			bus.disconnect(service, desktopPath, shortcuts, QStringLiteral("Deactivated"), this,
				       SLOT(deactivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
		}
		bus = QDBusConnection(QString());
		QDBusConnection::disconnectFromBus(connectionName);
	}
	sessionPath.clear();
}

void WaylandShortcuts::fail(const QString &reason)
{
	blog(LOG_WARNING, "[Zoominator] Wayland shortcuts: %s", reason.toUtf8().constData());
	stop();
}
