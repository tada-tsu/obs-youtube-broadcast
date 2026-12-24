/*
YouTube Broadcast via WebSocket
Copyright (C) 2026 tada-tsu

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

// OBS標準の「配信の管理」画面を obs-websocket から操作する。
// YouTubeとの通信はすべてOBS自身が行い、このプラグインは鍵にも認証にも触れない。

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>
#include <obs-websocket-api.h>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QTextDocument>
#include <QTimer>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <optional>
#include <string>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

namespace {

constexpr const char *VENDOR = "obs-youtube-broadcast";
constexpr int POLL_MS = 30;
constexpr qint64 TIMEOUT_MS = 45000;

struct Order {
	std::string id;
	QString title;
	// 省かれた項目は、画面に出ている値のまま使う
	std::optional<QString> description, privacy, latency, category;
	std::optional<bool> dvr, madeForKids;
	bool dryRun = false;
};

obs_websocket_vendor vendor = nullptr;
std::atomic<bool> busy{false};

QMainWindow *mainWindow()
{
	return static_cast<QMainWindow *>(obs_frontend_get_main_window());
}

// 依頼1件ぶんの操作。画面のスレッドだけで動く。
class Job : public QObject {
public:
	Job(QObject *parent, Order order) : QObject(parent), order(std::move(order))
	{
		clock.start();
		timer.setInterval(POLL_MS);
		connect(&timer, &QTimer::timeout, this, [this] { step(); });
	}

	void run()
	{
		const QString problem = blocker();
		if (!problem.isEmpty()) {
			finish(problem);
			return;
		}
		timer.start();
		// 画面が閉じるまで戻らない。その間も timer は動き続ける
		QMetaObject::invokeMethod(mainWindow(), "SetupBroadcast", Qt::DirectConnection);
		if (done)
			return;
		if (error.isEmpty() && !pressed)
			error = QStringLiteral("The broadcast dialog was closed");
		finish(error);
	}

	// 今は頼めない理由。頼めるなら空
	static QString blocker()
	{
		QMainWindow *window = mainWindow();
		if (!window || window->metaObject()->indexOfMethod("SetupBroadcast()") < 0)
			return QStringLiteral("This OBS version is not supported");
		// アカウント未接続のまま画面を開くとOBSが落ちるので、標準のボタンが出ているかで確かめる
		auto *button = window->findChild<QPushButton *>(QStringLiteral("broadcastButton"));
		if (!button || button->isHidden())
			return QStringLiteral("No YouTube account is connected in OBS");
		if (obs_frontend_streaming_active())
			return QStringLiteral("Already streaming");
		if (QApplication::activeModalWidget())
			return QStringLiteral("Another OBS dialog is open");
		return {};
	}

private:
	void step()
	{
		if (done)
			return;
		if (clock.elapsed() > TIMEOUT_MS) {
			// 何が出ているか分からないので閉じずに人へ任せる
			finish(QStringLiteral("Timed out"));
			return;
		}

		QWidget *modal = QApplication::activeModalWidget();
		if (auto *box = qobject_cast<QMessageBox *>(modal)) {
			// 「作成中」の画面にはボタンが無い。OKがあるのはエラーの知らせ
			if (QAbstractButton *ok = box->button(QMessageBox::Ok)) {
				QTextDocument text;
				text.setHtml(box->text());
				error = text.toPlainText();
				ok->click();
			}
			return;
		}

		if (!modal || qstrcmp(modal->metaObject()->className(), "OBSYoutubeActions") != 0 ||
		    !modal->isVisible())
			return;
		dialog = static_cast<QDialog *>(modal);

		if (!error.isEmpty()) {
			finish(error);
			dialog->reject();
			return;
		}
		if (filled)
			return;
		filled = true;

		const QString problem = fill();
		if (!problem.isEmpty() || order.dryRun) {
			finish(problem);
			press("cancelButton");
			return;
		}
		pressed = true;
		press("okButton");
	}

	template<typename T> T *part(const char *name) { return dialog->findChild<T *>(QString::fromLatin1(name)); }

	void press(const char *name)
	{
		if (auto *button = part<QPushButton>(name))
			button->click();
		else
			dialog->reject();
	}

	bool choose(const char *name, const std::optional<QString> &value)
	{
		auto *box = part<QComboBox>(name);
		if (!box)
			return false;
		if (!value)
			return true;
		const int index = box->findData(*value);
		if (index < 0)
			return false;
		box->setCurrentIndex(index);
		return true;
	}

	QString fill()
	{
		auto *tabs = part<QTabWidget>("tabWidget");
		auto *title = part<QLineEdit>("title");
		auto *description = part<QPlainTextEdit>("description");
		auto *later = part<QCheckBox>("checkScheduledLater");
		auto *remember = part<QCheckBox>("checkRememberSettings");
		auto *dvr = part<QCheckBox>("checkDVR");
		auto *kids = part<QRadioButton>("yesMakeForKids");
		auto *notKids = part<QRadioButton>("notMakeForKids");
		auto *ok = part<QPushButton>("okButton");
		if (!tabs || !title || !description || !later || !remember || !dvr || !kids || !notKids || !ok)
			return QStringLiteral("This OBS version is not supported");

		tabs->setCurrentIndex(0);
		later->setChecked(false);
		// 手で配信するときの「設定を記憶」を上書きしない
		remember->setChecked(false);
		title->setText(order.title);
		if (order.description)
			description->setPlainText(*order.description);
		if (!choose("privacyBox", order.privacy))
			return QStringLiteral("Unknown privacy");
		if (!choose("latencyBox", order.latency))
			return QStringLiteral("Unknown latency");
		if (!choose("categoryBox", order.category))
			return QStringLiteral("Unknown category");
		if (order.dvr)
			dvr->setChecked(*order.dvr);
		if (order.madeForKids)
			(*order.madeForKids ? kids : notKids)->setChecked(true);

		shown = obs_data_create();
		obs_data_set_string(shown, "title", title->text().toUtf8().constData());
		for (auto [key, name] : {std::pair{"privacy", "privacyBox"}, std::pair{"latency", "latencyBox"},
					 std::pair{"category", "categoryBox"}})
			obs_data_set_string(shown, key,
					    part<QComboBox>(name)->currentData().toString().toUtf8().constData());
		obs_data_set_bool(shown, "dvr", dvr->isChecked());
		obs_data_set_bool(shown, "madeForKids", kids->isChecked());

		if (!ok->isEnabled())
			return QStringLiteral("Some required settings are missing");
		return {};
	}

	// 空なら成功
	void finish(const QString &problem)
	{
		done = true;
		timer.stop();
		const bool success = problem.isEmpty();
		obs_log(success ? LOG_INFO : LOG_WARNING, "%s: %s", order.dryRun ? "dry run" : "go live",
			success ? "ok" : problem.toUtf8().constData());

		obs_data_t *data = obs_data_create();
		obs_data_set_string(data, "id", order.id.c_str());
		obs_data_set_bool(data, "success", success);
		obs_data_set_bool(data, "dryRun", order.dryRun);
		obs_data_set_string(data, "error", problem.toUtf8().constData());
		obs_data_set_int(data, "elapsedMs", clock.elapsed());
		if (shown) {
			obs_data_set_obj(data, "settings", shown);
			obs_data_release(shown);
			shown = nullptr;
		}
		obs_websocket_vendor_emit_event(vendor, "GoLiveFinished", data);
		obs_data_release(data);
	}

	Order order;
	QPointer<QDialog> dialog;
	QTimer timer;
	QElapsedTimer clock;
	QString error;
	obs_data_t *shown = nullptr;
	bool filled = false, pressed = false, done = false;
};

std::optional<QString> text(obs_data_t *data, const char *key)
{
	if (!obs_data_has_user_value(data, key))
		return {};
	return QString::fromUtf8(obs_data_get_string(data, key));
}

std::optional<bool> flag(obs_data_t *data, const char *key)
{
	if (!obs_data_has_user_value(data, key))
		return {};
	return obs_data_get_bool(data, key);
}

void refuse(obs_data_t *response, const char *why)
{
	obs_data_set_bool(response, "accepted", false);
	obs_data_set_string(response, "error", why);
}

// 受け付けだけを返し、結果は GoLiveFinished イベントで知らせる
void goLive(obs_data_t *request, obs_data_t *response, void *)
{
	Order order;
	order.id = obs_data_get_string(request, "id");
	order.title = text(request, "title").value_or(QString()).trimmed();
	order.description = text(request, "description");
	order.privacy = text(request, "privacy");
	order.latency = text(request, "latency");
	order.category = text(request, "category");
	order.dvr = flag(request, "dvr");
	order.madeForKids = flag(request, "madeForKids");
	order.dryRun = obs_data_get_bool(request, "dryRun");

	if (order.title.isEmpty() || order.title.size() > 100) {
		refuse(response, "title must be 1 to 100 characters");
		return;
	}
	QMainWindow *window = mainWindow();
	if (!window || busy.exchange(true)) {
		refuse(response, "Busy");
		return;
	}
	QMetaObject::invokeMethod(
		window,
		[window, order = std::move(order)]() mutable {
			auto *job = new Job(window, std::move(order));
			job->run();
			job->deleteLater();
			busy = false;
		},
		Qt::QueuedConnection);
	obs_data_set_bool(response, "accepted", true);
}

void getStatus(obs_data_t *, obs_data_t *response, void *)
{
	QMainWindow *window = mainWindow();
	QString problem = QStringLiteral("OBS is not ready");
	if (window) {
		// OBSの終了と重なると画面側が応えないことがあるので、待つ時間を限る
		auto answer = std::make_shared<std::promise<QString>>();
		auto future = answer->get_future();
		QMetaObject::invokeMethod(
			window, [answer] { answer->set_value(Job::blocker()); }, Qt::QueuedConnection);
		if (future.wait_for(std::chrono::seconds(1)) == std::future_status::ready)
			problem = future.get();
	}
	obs_data_set_string(response, "version", PLUGIN_VERSION);
	obs_data_set_bool(response, "busy", busy);
	obs_data_set_bool(response, "available", problem.isEmpty());
	obs_data_set_string(response, "reason", problem.toUtf8().constData());
}

} // namespace

bool obs_module_load(void)
{
	obs_log(LOG_INFO, "loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_post_load(void)
{
	vendor = obs_websocket_register_vendor(VENDOR);
	if (!vendor) {
		obs_log(LOG_WARNING, "obs-websocket was not found; the plugin stays idle");
		return;
	}
	obs_websocket_vendor_register_request(vendor, "GoLive", goLive, nullptr);
	obs_websocket_vendor_register_request(vendor, "GetStatus", getStatus, nullptr);
}
