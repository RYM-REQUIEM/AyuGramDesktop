// This is the source code of RequiemGram for Desktop.
#include "ayu/requiem/requiem_commands.h"

#include "apiwrap.h"
#include "ayu/requiem/requiem_ai_client.h"
#include "ayu/requiem/requiem_config.h"
#include "ayu/requiem/requiem_downloader.h"
#include "base/weak_ptr.h"
#include "data/data_histories.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_session.h"
#include "storage/localimageloader.h"
#include "storage/storage_media_prepare.h"
#include "styles/style_boxes.h"
#include "ui/chat/attach/attach_prepare.h"

#include <QtCore/QRegularExpression>

namespace Ayu::Requiem {
namespace {

thread_local bool sBypassInterceptor = false;

void SendPlainReply(
		not_null<History*> history,
		const Api::SendAction &baseAction,
		const QString &text) {
	Api::SendAction sendAction = baseAction;
	sendAction.clearDraft = false;
	sendAction.generateLocal = true;

	Api::MessageToSend msg(sendAction);
	msg.textWithTags = {text, {}};

	sBypassInterceptor = true;
	history->session().api().sendMessage(std::move(msg), std::nullopt);
	sBypassInterceptor = false;
}

QString ExtractFirstUrl(const QString &text) {
	const QRegularExpression re(u"https?://[^\\s\\)\\]>\"']+"_q);
	const auto m = re.match(text);
	return m.hasMatch() ? m.captured(0) : QString();
}

enum class CommandKind {
	None,
	List,
	Download,
	Summarize,
	Calc,
	Translate,
	AiAsk,
};

CommandKind ClassifyCommand(const QString &cmd) {
	const auto c = cmd.toLower();
	if (c == u"/list"_q || c == u"/ls"_q || c == u"/help"_q
		|| c == u"/список"_q || c == u"/сп"_q || c == u"/помощь"_q || c == u"/команды"_q) {
		return CommandKind::List;
	}
	if (c == u"/download"_q || c == u"/dl"_q || c == u"/скачать"_q || c == u"/ск"_q) {
		return CommandKind::Download;
	}
	if (c == u"/summarize"_q || c == u"/sum"_q || c == u"/суммаризация"_q || c == u"/сум"_q) {
		return CommandKind::Summarize;
	}
	if (c == u"/calc"_q || c == u"/c"_q || c == u"/калк"_q || c == u"/к"_q) {
		return CommandKind::Calc;
	}
	if (c == u"/translate"_q || c == u"/tr"_q || c == u"/перевод"_q || c == u"/пер"_q) {
		return CommandKind::Translate;
	}
	if (c == u"/ai"_q || c == u"/ask"_q || c == u"/ии"_q || c == u"/спроси"_q) {
		return CommandKind::AiAsk;
	}
	return CommandKind::None;
}

} // namespace

QString BuildCommandListText() {
	return u"RequiemGram Desktop — Актуальные команды (EN / RU):\n\n"_q
		+ u"• /список | /сп | /помощь | /list | /ls | /help — показать этот список команд\n"_q
		+ u"• /скачать | /ск | /download | /dl <url> — тихо скачать видео/фото (без подписи и сжатия, удаляет своё исходное сообщение со ссылкой)\n"_q
		+ u"• /суммаризация | /сум | /summarize | /sum [текст или ответ] — краткая выжимка через AI\n"_q
		+ u"• /калк | /к | /calc | /c <задача> — вычисления и решение задач\n"_q
		+ u"• /перевод | /пер | /translate | /tr <текст> — перевод текста\n"_q
		+ u"• /ии | /спроси | /ai | /ask <вопрос> — свободный AI-запрос (Gemini 4 Hydrogen / Groq fallback)"_q;
}

bool TryHandleOutgoingCommand(
		not_null<History*> history,
		const Api::SendAction &action,
		const QString &text,
		MsgId replyMsgId) {
	if (sBypassInterceptor) {
		return false;
	}
	const auto trimmed = text.trimmed();
	if (!trimmed.startsWith(u'/')) {
		return false;
	}
	const auto spaceIdx = trimmed.indexOf(QRegularExpression(u"\\s"_q));
	const auto cmdToken = (spaceIdx < 0) ? trimmed : trimmed.left(spaceIdx);
	const auto args = (spaceIdx < 0) ? QString() : trimmed.mid(spaceIdx + 1).trimmed();
	const auto kind = ClassifyCommand(cmdToken);
	if (kind == CommandKind::None) {
		return false;
	}

	if (kind == CommandKind::List) {
		SendPlainReply(history, action, BuildCommandListText());
		return true;
	}

	HistoryItem *replyItem = replyMsgId
		? history->peer->owner().message(history->peer->id, replyMsgId)
		: nullptr;
	const auto replyText = replyItem ? replyItem->originalText().text : QString();

	if (kind == CommandKind::Download) {
		const auto url = !ExtractFirstUrl(args).isEmpty()
			? ExtractFirstUrl(args)
			: ExtractFirstUrl(replyText);
		if (url.isEmpty()) {
			SendPlainReply(history, action, u"⚠️ Укажите ссылку для скачивания или ответьте на сообщение со ссылкой."_q);
			return true;
		}
		const auto weakSession = base::make_weak(&history->session());
		const auto peerId = history->peer->id;
		const auto ownReplyMsgId = (replyItem && replyItem->out() && replyItem->isRegular())
			? replyItem->id
			: MsgId(0);
		auto savedAction = action;
		savedAction.clearDraft = false;
		if (ownReplyMsgId) {
			savedAction.replyTo = {};
		}

		ResolveAndDownloadAsync(url, [weakSession, peerId, savedAction, ownReplyMsgId](const DownloadResult &res) {
			const auto session = weakSession.get();
			if (!session) {
				return;
			}
			const auto h = session->data().historyLoaded(peerId);
			if (!h) {
				return;
			}
			if (!res.ok || res.files.isEmpty()) {
				SendPlainReply(h, savedAction, res.error.isEmpty() ? u"⚠️ Не удалось скачать медиа по ссылке."_q : res.error);
				return;
			}
			auto list = Storage::PrepareMediaList(
				res.files,
				st::sendMediaPreviewSize,
				session->premium());
			for (auto &f : list.files) {
				f.caption = TextWithTags();
			}
			const auto sendType = (res.type == DownloadResult::MediaType::Document)
				? SendMediaType::File
				: SendMediaType::Photo;
			session->api().sendFiles(std::move(list), sendType, nullptr, savedAction);
			if (ownReplyMsgId) {
				h->owner().histories().deleteMessages(
					MessageIdsList{ FullMsgId(peerId, ownReplyMsgId) },
					true);
			}
		});
		return true;
	}

	const auto effectiveInput = !args.isEmpty() ? args : replyText;
	if (effectiveInput.isEmpty()) {
		SendPlainReply(history, action, u"⚠️ Передайте текст аргументом или ответом на сообщение."_q);
		return true;
	}

	QString sysPrompt;
	switch (kind) {
	case CommandKind::Summarize:
		sysPrompt = u"Сделай краткую, структурированную выжимку ключевых мыслей на русском."_q;
		break;
	case CommandKind::Calc:
		sysPrompt = u"Реши задачу пошагово, чётко и выдели финальный ответ."_q;
		break;
	case CommandKind::Translate:
		sysPrompt = u"Переведи текст естественно на русский (если он на русском — на английский)."_q;
		break;
	default:
		sysPrompt = u"Ответь точно, кратко и по делу."_q;
		break;
	}

	const auto weakSession = base::make_weak(&history->session());
	const auto peerId = history->peer->id;
	QueryAiAsync(sysPrompt, effectiveInput, QString(), [weakSession, peerId, action](const AiResult &res) {
		const auto session = weakSession.get();
		if (!session) {
			return;
		}
		const auto h = session->data().historyLoaded(peerId);
		if (!h) {
			return;
		}
		if (res.ok) {
			SendPlainReply(h, action, res.text);
		} else {
			SendPlainReply(h, action, u"⚠️ Ошибка AI (%1): %2"_q.arg(res.providerUsed, res.error));
		}
	});
	return true;
}

} // namespace Ayu::Requiem
