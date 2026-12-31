// This is the source code of RequiemGram for Desktop.
#pragma once

#include "api/api_common.h"

namespace Ayu::Requiem {

// Returns true if the outgoing text started with a RequiemGram `/` userbot command
// and was intercepted & dispatched asynchronously (so normal text send should skip).
bool TryHandleOutgoingCommand(
	not_null<History*> history,
	const Api::SendAction &action,
	const QString &text,
	MsgId serverOrLocalReplyId);

[[nodiscard]] QString BuildCommandListText();

} // namespace Ayu::Requiem
