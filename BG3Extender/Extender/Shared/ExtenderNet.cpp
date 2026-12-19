#include <stdafx.h>
#include <Extender/Shared/ExtenderNet.h>
#pragma warning(push)
#pragma warning(disable:4267)
#include <Extender/Shared/ExtenderProtocol.pb.h>
#pragma warning(pop)

#include <Extender/Client/ClientNetworking.inl>
#include <Extender/Server/ServerNetworking.inl>

BEGIN_NS(net)

Message* MessageFactory::GetFreeMessage(uint32_t messageId)
{
    if (messageId < MessagePools.size()) {
        EnterCriticalSection(&CriticalSection);
        auto msg = MessagePools[messageId]->GetFreeMessage();
        LeaveCriticalSection(&CriticalSection);
        return msg;
    } else {
        ERR("GetFreeMessage(): Message factory not registered for this message type?");
        return nullptr;
    }
}

void MessageFactory::Grow(uint32_t lastMessageId)
{
    if (MessagePools.size() <= lastMessageId) {
        EnterCriticalSection(&CriticalSection);
        unsigned size = MessagePools.size();
        while (MessagePools.size() <= lastMessageId) {
            MessagePools.push_back(nullptr);
        }
        LeaveCriticalSection(&CriticalSection);
    }
}

void MessageFactory::Register(uint32_t messageId, Message* tmpl)
{
    Grow(messageId);

    auto pool = GameAlloc<MessagePool>();
    pool->Template = tmpl;
    MessagePools[messageId] = pool;
}

Message* MessagePool::GetFreeMessage()
{
    if (Messages.empty()) {
        for (unsigned i = 0; i < GrowSize; i++) {
            Messages.push_back(Template->CreateNew());
        }
    }

    if (Messages.empty()) {
        ERR("GetFreeMessage(): No free space left in message pool");
        return nullptr;
    }

    auto msg = Messages.pop();
    LeasedMessages.push_back(msg);
    return msg;
}

std::optional<UserId> GameServer::GetLocalUserId() const
{
    if (!LocalPeerId) return {};

    auto peerInfo = PeerInfo.find(LocalPeerId);
    if (peerInfo) {
        for (auto const& it : peerInfo.Value().Players) {
            return UserId(LocalPeerId, it.Key);
        }
    }

    return {};
}

ExtenderProtocolBase::~ExtenderProtocolBase() {}

ProtocolResult ExtenderProtocolBase::ProcessMsg(void * Unused, net::MessageContext * Context, net::Message * Msg)
{
    if (Msg->MsgId == ExtenderMessage::MessageId) {
        auto msg = static_cast<ExtenderMessage*>(Msg);
        if (msg->IsValid()) {
            ProcessExtenderMessage(*Context, msg->GetMessage());
        }
        return ProtocolResult::Handled;
    }

    return ProtocolResult::Unhandled;
}

ProtocolResult ExtenderProtocolBase::PreUpdate(GameTime const& time)
{
    return ProtocolResult::Handled;
}

ProtocolResult ExtenderProtocolBase::PostUpdate(GameTime const& time)
{
    return ProtocolResult::Handled;
}

void ExtenderProtocolBase::OnAddedToHost()
{
}

void ExtenderProtocolBase::OnRemovedFromHost()
{
}

void ExtenderProtocolBase::Reset()
{
}

void ExtenderProtocolBase::DoSyncUserVars(MsgUserVars const& msg)
{
    auto state = gExtender->GetCurrentExtensionState();
    for (auto const& var : msg.vars()) {
        if (var.type() == UserVarType::MODULE_VAR) {
            state->GetModVariables().NetworkSync(var);
        } else {
            state->GetUserVariables().NetworkSync(var);
        }
    }
}

void ExtenderProtocolBase::SyncUserVars(MsgUserVars const& msg)
{
    auto state = gExtender->GetCurrentExtensionState();
    if (!state) {
        ERR("Tried to sync user vars without the extension state being initialized!");
        return;
    }

    if (state->GetUserVariables().HasCache()) {
        LuaVirtualPin lua(state);
        if (lua) {
            DoSyncUserVars(msg);
        }
    } else {
        // If the Lua state was not yet initialized, it is safe to write uservars without a lock,
        // since we won't enter the Lua VM
        DoSyncUserVars(msg);
    }
}

ExtenderMessage::ExtenderMessage()
{
    MsgId = MessageId;
    Reset();
}

ExtenderMessage::~ExtenderMessage() {}

void ExtenderMessage::Serialize(BitstreamSerializer & serializer)
{
    auto& msg = GetMessage();
    if (serializer.IsWriting) {
        uint32_t size = (uint32_t)msg.ByteSizeLong();
        if (size <= MaxTotalMessageLength) {
            void* buf = GameAllocRaw(size);
            if (msg.SerializeToArray(buf, size)) {
                serializer.WriteBytes(&size, sizeof(size));
                serializer.WriteBytes(buf, size);
            } else {
                uint32_t dummy = 0;
                serializer.WriteBytes(&dummy, sizeof(dummy));
                OsiError("Failed to serialize extender message");
            }
            GameFree(buf);
        } else {
            // Zero length indicates that a packet failed to serialize
            uint32_t dummy = 0;
            serializer.WriteBytes(&dummy, sizeof(dummy));
            OsiError("Tried to write packet of size " << size << ", max size is " << MaxTotalMessageLength);
        }
    } else {
        uint32_t size = 0;
        valid_ = false;
        serializer.ReadBytes(&size, sizeof(size));
        if (size > MaxTotalMessageLength) {
            OsiError("Tried to read packet of size " << size << ", max size is " << MaxTotalMessageLength);
        } else if (size > 0) {
            void * buf = GameAllocRaw(size);
            serializer.ReadBytes(buf, size);
            valid_ = msg.ParseFromArray(buf, size);
            GameFree(buf);

            if (!valid_) {
                OsiError("Failed to decode extender message");
            }
        }
    }
}

void ExtenderMessage::Unknown() {}

net::Message * ExtenderMessage::CreateNew()
{
    return new ExtenderMessage();
}

void ExtenderMessage::Reset()
{
    message_.reset(GameAlloc<MessageWrapper>());
    valid_ = false;
}

void BaseNetworkManager::Update()
{
    ProcessLocalMessages();
}

void BaseNetworkManager::OnResetExtensionState()
{
    // clear() isn't safe while the other thread pushes; try_pop is
    LocalMessage msg;
    while (localMessages_.try_pop(msg)) {}
}

void BaseNetworkManager::ProcessLocalMessages()
{
    OPTICK_EVENT(Optick::Category::Network);
    LocalMessage msg;
    while (localMessages_.try_pop(msg)) {
        HandleLocalMessage(msg);
    }
}

END_NS()
