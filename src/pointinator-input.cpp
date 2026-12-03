#include "pointinator-input.hpp"

#include <obs-module.h>

#include <QDBusConnectionInterface>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QUuid>

#include <cmath>

namespace {

const QString service = QStringLiteral("org.arkades.Pointinator");
const QString endpoint = QStringLiteral("/org/arkades/Pointinator");
const QString interface = QStringLiteral("org.arkades.Pointinator.Input1");
const QString connectionName = QStringLiteral("zoominator-pointinator");

std::optional<PointinatorFrame> decode_frame(qulonglong timestampUs, const QString &output, double x, double y,
					     const QVariantMap &changes)
{
	const auto device = changes.value(QStringLiteral("device"));
	if (device.typeId() != QMetaType::QString || output.isEmpty() || !std::isfinite(x) || !std::isfinite(y))
		return {};

	PointinatorFrame frame{};
	if (device.toString() == QStringLiteral("mouse"))
		frame.device = PointinatorFrame::Device::Mouse;
	else if (device.toString() == QStringLiteral("pen"))
		frame.device = PointinatorFrame::Device::Pen;
	else
		return {};

	frame.timestampUs = timestampUs;
	frame.output = output;
	frame.position = QPointF(x, y);

	const auto button = changes.value(QStringLiteral("button"));
	const auto pressed = changes.value(QStringLiteral("pressed"));
	if (button.isValid() || pressed.isValid()) {
		if (button.typeId() != QMetaType::QString || button.toString().isEmpty() ||
		    pressed.typeId() != QMetaType::Bool)
			return {};
		frame.button = PointinatorFrame::Button{button.toString(), pressed.toBool()};
	}

	const auto tipDown = changes.value(QStringLiteral("tip_down"));
	const auto pressure = changes.value(QStringLiteral("pressure"));
	if (tipDown.isValid()) {
		if (frame.device != PointinatorFrame::Device::Pen || tipDown.typeId() != QMetaType::Bool)
			return {};
		frame.tipDown = tipDown.toBool();
	}
	if (pressure.isValid()) {
		if (frame.device != PointinatorFrame::Device::Pen || pressure.typeId() != QMetaType::UInt ||
		    pressure.toUInt() > 65535)
			return {};
		frame.pressure = pressure.toUInt();
	}

	return frame;
}

} // namespace

PointinatorInput::PointinatorInput(QObject *parent) : QObject(parent), bus(connectionName) {}

PointinatorInput::~PointinatorInput()
{
	stop();
}

void PointinatorInput::setEnabled(bool enabled)
{
	if (!enabled) {
		stop();
		return;
	}
	if (watcher)
		return;

	bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName);
	if (!bus.isConnected()) {
		blog(LOG_WARNING, "[Zoominator] Pointinator: the session D-Bus is unavailable.");
		stop();
		return;
	}

	watcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
	connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &PointinatorInput::ownerChanged);

	const auto currentOwner = bus.interface()->serviceOwner(service);
	if (currentOwner.isValid())
		startSession(currentOwner.value());
	else
		blog(LOG_INFO, "[Zoominator] Pointinator: waiting for the companion.");
}

bool PointinatorInput::isActive() const
{
	return active;
}

void PointinatorInput::setActive(bool on)
{
	if (active == on)
		return;
	active = on;
	emit activeChanged(on);
}

void PointinatorInput::ownerChanged(const QString &, const QString &, const QString &newOwner)
{
	if (owner == newOwner)
		return;
	stopSession();
	if (!newOwner.isEmpty())
		startSession(newOwner);
}

void PointinatorInput::startSession(const QString &newOwner)
{
	owner = newOwner;
	const uint attempt = generation;
	sessionPath = endpoint + QStringLiteral("/sessions/input_") + QUuid::createUuid().toString(QUuid::Id128);
	// The client chooses the path so it can subscribe before the first frame.
	if (!bus.connect(owner, sessionPath, interface, QStringLiteral("InputFrame"), this,
			 SLOT(inputFrame(qulonglong,QString,double,double,QVariantMap,QDBusMessage)))) {
		blog(LOG_WARNING, "[Zoominator] Pointinator: could not subscribe to input frames.");
		stopSession();
		return;
	}

	auto request = QDBusMessage::createMethodCall(owner, endpoint, interface, QStringLiteral("Start"));
	request << QVariant::fromValue(QDBusObjectPath(sessionPath));
	auto *pending = new QDBusPendingCallWatcher(bus.asyncCall(request), this);
	connect(pending, &QDBusPendingCallWatcher::finished, this, [this, attempt](auto *finished) {
		QDBusPendingReply<> reply = *finished;
		finished->deleteLater();
		if (attempt != generation)
			return;
		if (reply.isError()) {
			blog(LOG_WARNING, "[Zoominator] Pointinator: could not start input: %s",
			     reply.error().message().toUtf8().constData());
			stopSession();
			return;
		}
		setActive(true);
		blog(LOG_INFO, "[Zoominator] Pointinator: input session started.");
	});
}

void PointinatorInput::inputFrame(qulonglong timestampUs, const QString &output, double x, double y,
				 const QVariantMap &changes, const QDBusMessage &message)
{
	if (sessionPath.isEmpty() || message.path() != sessionPath || message.service() != owner ||
	    timestampUs < lastTimestampUs)
		return;

	if (const auto frame = decode_frame(timestampUs, output, x, y, changes)) {
		lastTimestampUs = timestampUs;
		// The companion can send the first frame just as Qt queues the Start reply.
		setActive(true);
		emit frameReceived(*frame);
	}
}

void PointinatorInput::stopSession()
{
	++generation;
	if (!owner.isEmpty()) {
		bus.disconnect(owner, sessionPath, interface, QStringLiteral("InputFrame"), this,
			       SLOT(inputFrame(qulonglong,QString,double,double,QVariantMap,QDBusMessage)));
		if (!sessionPath.isEmpty()) {
			auto request = QDBusMessage::createMethodCall(owner, endpoint, interface, QStringLiteral("Stop"));
			request << QVariant::fromValue(QDBusObjectPath(sessionPath));
			bus.call(request, QDBus::NoBlock);
		}
	}
	owner.clear();
	sessionPath.clear();
	lastTimestampUs = 0;
	setActive(false);
}

void PointinatorInput::stop()
{
	delete watcher;
	watcher = nullptr;
	stopSession();
	bus = QDBusConnection(QString());
	QDBusConnection::disconnectFromBus(connectionName);
}
