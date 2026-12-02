#include "flatbuffer_message_builder.h"
#include <iostream>

namespace FlatbufferMessageBuilder {
std::string finish(flatbuffers::FlatBufferBuilder &builder, flatbuffers::Offset<Message> message) {
  builder.Finish(message);
  return std::string(reinterpret_cast<const char*>(builder.GetBufferPointer()), builder.GetSize());
}

std::string buildHostMessage(int room_id, const std::string &session_token) {
  flatbuffers::FlatBufferBuilder builder;

  auto token = builder.CreateString(session_token);
  auto payload = CreateHostPayloadType(builder, room_id, token);
  auto message = CreateMessage(builder, MessageType_Host,
                               Payload_HostPayloadType, payload.Union());

  builder.Finish(message);

  uint8_t *buf = builder.GetBufferPointer();

  std::string dataAsString = std::string(reinterpret_cast<const char*>(buf), builder.GetSize());

  return dataAsString;
}

std::string buildJoinMessage(const std::string &session_token) {
  flatbuffers::FlatBufferBuilder builder;

  auto token = builder.CreateString(session_token);
  auto payload = CreateJoinPayloadType(builder, true, token);
  auto message = CreateMessage(builder, MessageType_Join,
                               Payload_JoinPayloadType, payload.Union());

  builder.Finish(message);

  uint8_t *buf = builder.GetBufferPointer();

  std::string dataAsString = std::string(reinterpret_cast<const char*>(buf), builder.GetSize());

  return dataAsString;
}

std::string buildResumeMessage(bool success, int room_id, bool is_host, const std::string &name) {
  flatbuffers::FlatBufferBuilder builder;

  auto name_offset = builder.CreateString(name);
  auto payload = CreateResumePayloadType(builder, success, room_id, is_host, name_offset);
  return finish(builder, CreateMessage(builder, MessageType_Resume, Payload_ResumePayloadType, payload.Union()));
}

std::string buildConnectionMessage(const std::string &name, ConnectionState state) {
  flatbuffers::FlatBufferBuilder builder;

  auto name_offset = builder.CreateString(name);
  auto payload = CreateConnectionPayloadType(builder, name_offset, state);
  return finish(builder, CreateMessage(builder, MessageType_Connection, Payload_ConnectionPayloadType, payload.Union()));
}

std::string buildPauseMessage(bool pause) {
  flatbuffers::FlatBufferBuilder builder;

  auto payload = CreatePausePayloadType(builder, pause);
  return finish(builder, CreateMessage(builder, MessageType_Pause, Payload_PausePayloadType, payload.Union()));
}

};
