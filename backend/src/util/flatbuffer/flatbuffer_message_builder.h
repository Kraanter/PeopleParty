#ifndef FLATBUFFER_MESSAGE_BUILDER_H
#define FLATBUFFER_MESSAGE_BUILDER_H

#include "../../flatbuffer/messageClass_generated.h"

namespace FlatbufferMessageBuilder {
std::string buildHostMessage(int room_id, const std::string &session_token);
std::string buildJoinMessage(const std::string &session_token);
std::string buildResumeMessage(bool success, int room_id, bool is_host, const std::string &name);
std::string buildConnectionMessage(const std::string &name, ConnectionState state);
std::string buildPauseMessage(bool pause);
};

#endif  // FLATBUFFER_MESSAGE_BUILDER_H
