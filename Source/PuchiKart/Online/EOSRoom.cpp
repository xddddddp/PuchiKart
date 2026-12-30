#include "EOSRoom.h"
#include "eos_sdk.h"
#include "eos_connect.h"
#include "eos_p2p.h"
#include "eos_sessions.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <deque>
#include <vector>
#include <thread>

namespace pk {
namespace {
unsigned SDKUsers=0;
bool OwnSDK=false;
constexpr unsigned char Channel=8;
constexpr int Slots=8;
constexpr size_t MaxQueued=32768;
bool Hex32(const std::string& value) {
    return value.size()==32 && value.find_first_not_of("0123456789abcdef")==std::string::npos;
}
std::string IdString(EOS_ProductUserId id) {
    char value[EOS_PRODUCTUSERID_MAX_LENGTH+1]{};
    int32_t size=sizeof(value);
    return EOS_ProductUserId_ToString(id,value,&size)==EOS_EResult::EOS_Success?value:"";
}
}

struct EOSRoom::Impl {
    struct Operation {
        Impl* self;
        unsigned generation;
        int link=-1;
        bool done=false,refresh=false;
        std::string name;
    };
    struct Link {
        int id=-1;
        EOS_ProductUserId user=nullptr;
        bool ready=false,taken=false,closed=false;
        double age=0;
        std::deque<unsigned char> bytes;
    };
    EOS_HPlatform platform=nullptr;
    EOS_HConnect connect=nullptr;
    EOS_HP2P p2p=nullptr;
    EOS_HSessions sessions=nullptr;
    EOS_ProductUserId user=nullptr,host=nullptr;
    EOS_P2P_SocketId socket{};
    EOS_NotificationId incoming=EOS_INVALID_NOTIFICATIONID,closed=EOS_INVALID_NOTIFICATIONID,expiry=EOS_INVALID_NOTIFICATIONID;
    EOSConfig config;
    std::string error,invitation,userId,sessionName;
    std::vector<std::unique_ptr<Operation>> operations;
    std::vector<Link> links;
    unsigned generation=0;
    int nextLink=0;
    int destructions=0;
    bool sdk=false,active=false,ready=false,hosting=false,sealed=false,sessionCreated=false,sessionStarted=false;
    double age=0;

    Operation* Op(int link=-1,bool refresh=false) {
        auto value=std::make_unique<Operation>();
        value->self=this;value->generation=generation;value->link=link;
        value->refresh=refresh;value->name=sessionName;
        auto* result=value.get();operations.push_back(std::move(value));return result;
    }
    static Operation& Finish(void* data) { auto& op=*static_cast<Operation*>(data);op.done=true;return op; }
    bool Current(const Operation& op) const { return active && op.generation==generation; }
    Link* Find(int id) {
        for(auto& link:links)if(link.id==id)return &link;
        return nullptr;
    }
    Link* Find(EOS_ProductUserId id) {
        for(auto& link:links)if(link.user==id && !link.closed)return &link;
        return nullptr;
    }
    void Fail(const char* operation,EOS_EResult result) {
        error=std::string(operation)+" ("+EOS_EResult_ToString(result)+")";
        Stop();
    }
    void DestroySession(const std::string& name) {
        EOS_Sessions_DestroySessionOptions options{};
        options.ApiVersion=EOS_SESSIONS_DESTROYSESSION_API_LATEST;options.SessionName=name.c_str();
        ++destructions;
        EOS_Sessions_DestroySession(sessions,&options,this,[](const EOS_Sessions_DestroySessionCallbackInfo* data){
            --static_cast<Impl*>(data->ClientData)->destructions;
        });
    }
    void Stop() {
        const bool wasActive=active;
        active=ready=sessionStarted=false;sealed=true;++generation;
        if(incoming!=EOS_INVALID_NOTIFICATIONID)EOS_P2P_RemoveNotifyPeerConnectionRequest(p2p,incoming);
        if(closed!=EOS_INVALID_NOTIFICATIONID)EOS_P2P_RemoveNotifyPeerConnectionClosed(p2p,closed);
        if(expiry!=EOS_INVALID_NOTIFICATIONID)EOS_Connect_RemoveNotifyAuthExpiration(connect,expiry);
        incoming=closed=expiry=EOS_INVALID_NOTIFICATIONID;
        if(wasActive && user && p2p) {
            EOS_P2P_CloseConnectionsOptions options{};
            options.ApiVersion=EOS_P2P_CLOSECONNECTIONS_API_LATEST;options.LocalUserId=user;options.SocketId=&socket;
            EOS_P2P_CloseConnections(p2p,&options);
        }
        if(sessionCreated){DestroySession(sessionName);sessionCreated=false;}
        for(auto& link:links){link.closed=true;link.bytes.clear();}
        invitation.clear();
    }
    ~Impl() {
        Stop();
        if(platform){
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(1500);
            do {
                EOS_Platform_Tick(platform);
                const bool pending=destructions>0 || std::any_of(operations.begin(),operations.end(),[](const auto& op){return !op->done;});
                if(!pending)break;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }while(std::chrono::steady_clock::now()<deadline);
            EOS_Platform_Release(platform);
        }
        if(sdk && --SDKUsers==0 && OwnSDK){EOS_Shutdown();OwnSDK=false;}
    }
    bool Initialize(const EOSConfig& value) {
        if(platform) {
            if(config.product!=value.product || config.sandbox!=value.sandbox || config.deployment!=value.deployment ||
                config.client!=value.client || config.secret!=value.secret){error="Reinicia el juego para cambiar la configuración de EOS.";return false;}
            return true;
        }
        if(value.product.empty()||value.sandbox.empty()||value.deployment.empty()||value.client.empty()||value.secret.empty()) {
            error="Falta configurar Config/DefaultOnline.ini.";return false;
        }
        config=value;
        if(!sdk && !SDKUsers) {
            EOS_InitializeOptions options{};options.ApiVersion=EOS_INITIALIZE_API_LATEST;
            options.ProductName="Puchi Kart";options.ProductVersion="0.6.0-pk10";
            const auto result=EOS_Initialize(&options);
            if(result!=EOS_EResult::EOS_Success && result!=EOS_EResult::EOS_AlreadyConfigured){error="No se pudo iniciar EOS.";return false;}
            OwnSDK=result==EOS_EResult::EOS_Success;
        }
        if(!sdk){++SDKUsers;sdk=true;}
        EOS_Platform_Options options{};options.ApiVersion=EOS_PLATFORM_OPTIONS_API_LATEST;
        options.ProductId=config.product.c_str();options.SandboxId=config.sandbox.c_str();
        options.DeploymentId=config.deployment.c_str();
        options.ClientCredentials.ClientId=config.client.c_str();options.ClientCredentials.ClientSecret=config.secret.c_str();
        options.Flags=EOS_PF_DISABLE_OVERLAY;options.TickBudgetInMilliseconds=2;
        options.CacheDirectory=config.cache.empty()?nullptr:config.cache.c_str();
        platform=EOS_Platform_Create(&options);
        if(!platform){error="EOS no pudo crear la plataforma. Revisá los identificadores del producto.";return false;}
        connect=EOS_Platform_GetConnectInterface(platform);p2p=EOS_Platform_GetP2PInterface(platform);
        sessions=EOS_Platform_GetSessionsInterface(platform);
        EOS_P2P_SetRelayControlOptions relay{};relay.ApiVersion=EOS_P2P_SETRELAYCONTROL_API_LATEST;
        relay.RelayControl=config.forceRelay?EOS_ERelayControl::EOS_RC_ForceRelays:EOS_ERelayControl::EOS_RC_AllowRelays;
        const auto result=EOS_P2P_SetRelayControl(p2p,&relay);
        if(result!=EOS_EResult::EOS_Success){error="No se pudo configurar el relay de EOS.";return false;}
        return true;
    }
    void Login(bool refresh=false) {
        EOS_Connect_Credentials credentials{};credentials.ApiVersion=EOS_CONNECT_CREDENTIALS_API_LATEST;
        credentials.Type=EOS_EExternalCredentialType::EOS_ECT_DEVICEID_ACCESS_TOKEN;
        EOS_Connect_UserLoginInfo info{};info.ApiVersion=EOS_CONNECT_USERLOGININFO_API_LATEST;info.DisplayName="Piloto";
        EOS_Connect_LoginOptions options{};options.ApiVersion=EOS_CONNECT_LOGIN_API_LATEST;
        options.Credentials=&credentials;options.UserLoginInfo=&info;
        EOS_Connect_Login(connect,&options,Op(-1,refresh),[](const EOS_Connect_LoginCallbackInfo* data){
            auto& op=Finish(data->ClientData);auto& self=*op.self;
            if(!self.Current(op))return;
            if(data->ResultCode==EOS_EResult::EOS_InvalidUser && !op.refresh) {
                EOS_Connect_CreateUserOptions create{};create.ApiVersion=EOS_CONNECT_CREATEUSER_API_LATEST;
                create.ContinuanceToken=data->ContinuanceToken;
                EOS_Connect_CreateUser(self.connect,&create,self.Op(),[](const EOS_Connect_CreateUserCallbackInfo* created){
                    auto& request=Finish(created->ClientData);auto& room=*request.self;
                    if(!room.Current(request))return;
                    if(created->ResultCode!=EOS_EResult::EOS_Success){room.Fail("Crear usuario",created->ResultCode);return;}
                    room.LoggedIn(created->LocalUserId);
                });
            } else if(data->ResultCode!=EOS_EResult::EOS_Success)self.Fail("Conectar usuario",data->ResultCode);
            else if(!op.refresh)self.LoggedIn(data->LocalUserId);
            else if(self.user!=data->LocalUserId)self.Fail("Cambió la identidad del jugador",EOS_EResult::EOS_InvalidUser);
        });
    }
    void LoggedIn(EOS_ProductUserId id) {
        user=id;userId=IdString(id);
        if(!hosting && user==host){Fail("Esta sala pertenece a tu mismo usuario. Probá desde otra computadora",EOS_EResult::EOS_InvalidUser);return;}
        EOS_Connect_AddNotifyAuthExpirationOptions auth{};auth.ApiVersion=EOS_CONNECT_ADDNOTIFYAUTHEXPIRATION_API_LATEST;

        expiry=EOS_Connect_AddNotifyAuthExpiration(connect,&auth,this,[](const EOS_Connect_AuthExpirationCallbackInfo* data){
            auto& self=*static_cast<Impl*>(data->ClientData);if(self.active)self.Login(true);
        });
        EOS_P2P_AddNotifyPeerConnectionRequestOptions request{};
        request.ApiVersion=EOS_P2P_ADDNOTIFYPEERCONNECTIONREQUEST_API_LATEST;request.LocalUserId=user;request.SocketId=&socket;
        incoming=EOS_P2P_AddNotifyPeerConnectionRequest(p2p,&request,this,[](const EOS_P2P_OnIncomingConnectionRequestInfo* data){
            auto& self=*static_cast<Impl*>(data->ClientData);self.Incoming(data);
        });
        EOS_P2P_AddNotifyPeerConnectionClosedOptions close{};
        close.ApiVersion=EOS_P2P_ADDNOTIFYPEERCONNECTIONCLOSED_API_LATEST;close.LocalUserId=user;close.SocketId=&socket;
        closed=EOS_P2P_AddNotifyPeerConnectionClosed(p2p,&close,this,[](const EOS_P2P_OnRemoteConnectionClosedInfo* data){
            auto& self=*static_cast<Impl*>(data->ClientData);
            if(!self.active || !data->SocketId || std::strcmp(data->SocketId->SocketName,self.socket.SocketName)!=0)return;
            if(auto* link=self.Find(data->RemoteUserId)){self.Drop(*link);}
        });
        if(incoming==EOS_INVALID_NOTIFICATIONID||closed==EOS_INVALID_NOTIFICATIONID||expiry==EOS_INVALID_NOTIFICATIONID){
            Fail("Registrar notificaciones",EOS_EResult::EOS_UnexpectedError);return;
        }
        if(!hosting) {
            Link link;link.id=nextLink++;link.user=host;link.ready=link.taken=true;links.push_back(std::move(link));
            ready=true;return;
        }
        EOS_Sessions_CreateSessionModificationOptions options{};
        options.ApiVersion=EOS_SESSIONS_CREATESESSIONMODIFICATION_API_LATEST;options.SessionName=sessionName.c_str();
        options.BucketId="PuchiKart-V6-p10";options.MaxPlayers=Slots;options.LocalUserId=user;options.bSanctionsEnabled=EOS_TRUE;
        EOS_HSessionModification modification=nullptr;
        auto result=EOS_Sessions_CreateSessionModification(sessions,&options,&modification);
        if(result!=EOS_EResult::EOS_Success){Fail("Crear sala",result);return;}
        EOS_SessionModification_SetPermissionLevelOptions privacy{};
        privacy.ApiVersion=EOS_SESSIONMODIFICATION_SETPERMISSIONLEVEL_API_LATEST;privacy.PermissionLevel=EOS_EOnlineSessionPermissionLevel::EOS_OSPF_InviteOnly;
        result=EOS_SessionModification_SetPermissionLevel(modification,&privacy);
        EOS_SessionModification_SetJoinInProgressAllowedOptions joining{};
        // One private EOS session spans all races. Incoming gates admission
        // by socket, seat count and the per-race seal, including on re-entry.
        joining.ApiVersion=EOS_SESSIONMODIFICATION_SETJOININPROGRESSALLOWED_API_LATEST;joining.bAllowJoinInProgress=EOS_TRUE;
        if(result==EOS_EResult::EOS_Success)result=EOS_SessionModification_SetJoinInProgressAllowed(modification,&joining);
        if(result==EOS_EResult::EOS_Success) {
            EOS_Sessions_UpdateSessionOptions update{};update.ApiVersion=EOS_SESSIONS_UPDATESESSION_API_LATEST;
            update.SessionModificationHandle=modification;
            EOS_Sessions_UpdateSession(sessions,&update,Op(),[](const EOS_Sessions_UpdateSessionCallbackInfo* data){
                auto& op=Finish(data->ClientData);auto& self=*op.self;
                if(!self.Current(op)){if(data->ResultCode==EOS_EResult::EOS_Success)self.DestroySession(op.name);return;}
                if(data->ResultCode!=EOS_EResult::EOS_Success){self.Fail("Guardar sala privada",data->ResultCode);return;}
                self.sessionCreated=true;self.Register(self.user,-1);
            });
        }
        EOS_SessionModification_Release(modification);
        if(result!=EOS_EResult::EOS_Success)Fail("Configurar sala privada",result);
    }
    void Register(EOS_ProductUserId id,int link) {
        EOS_Sessions_RegisterPlayersOptions options{};options.ApiVersion=EOS_SESSIONS_REGISTERPLAYERS_API_LATEST;
        options.SessionName=sessionName.c_str();options.PlayersToRegister=&id;options.PlayersToRegisterCount=1;
        EOS_Sessions_RegisterPlayers(sessions,&options,Op(link),[](const EOS_Sessions_RegisterPlayersCallbackInfo* data){
            auto& op=Finish(data->ClientData);auto& self=*op.self;
            if(!self.Current(op))return;
            if(data->ResultCode!=EOS_EResult::EOS_Success || data->RegisteredPlayersCount!=1 || data->SanctionedPlayersCount) {
                if(op.link<0)self.Fail("Registrar anfitrión",data->ResultCode==EOS_EResult::EOS_Success?EOS_EResult::EOS_AccessDenied:data->ResultCode);
                else if(auto* link=self.Find(op.link))self.Drop(*link);
                return;
            }
            if(op.link<0){self.ready=true;self.invitation="PK10."+self.userId+"."+self.socket.SocketName;}
            else if(auto* link=self.Find(op.link);link) {
                if(!link->closed)link->ready=true;
                else {
                    EOS_Sessions_UnregisterPlayersOptions remove{};remove.ApiVersion=EOS_SESSIONS_UNREGISTERPLAYERS_API_LATEST;
                    remove.SessionName=op.name.c_str();remove.PlayersToUnregister=&link->user;remove.PlayersToUnregisterCount=1;
                    EOS_Sessions_UnregisterPlayers(self.sessions,&remove,nullptr,[](const EOS_Sessions_UnregisterPlayersCallbackInfo*){});
                }
            }
        });
    }
    void Incoming(const EOS_P2P_OnIncomingConnectionRequestInfo* data) {
        if(!active || !ready || !data->SocketId || std::strcmp(data->SocketId->SocketName,socket.SocketName)!=0)return;
        if(!hosting && data->RemoteUserId!=host)return;
        Link* known=Find(data->RemoteUserId);
        if(hosting && !known) {
            int count=0;for(const auto& link:links)if(!link.closed)++count;
            if(sealed || count>=Slots-1 || links.size()>=128)return;
        }
        EOS_P2P_AcceptConnectionOptions options{};options.ApiVersion=EOS_P2P_ACCEPTCONNECTION_API_LATEST;
        options.LocalUserId=user;options.RemoteUserId=data->RemoteUserId;options.SocketId=&socket;
        if(EOS_P2P_AcceptConnection(p2p,&options)!=EOS_EResult::EOS_Success)return;
        if(hosting && !known) {
            Link link;link.id=nextLink++;link.user=data->RemoteUserId;
            const int id=link.id;links.push_back(std::move(link));Register(data->RemoteUserId,id);
        }
    }
    void Drop(Link& link) {
        if(link.closed)return;
        link.closed=true;link.bytes.clear();
        EOS_P2P_CloseConnectionOptions close{};close.ApiVersion=EOS_P2P_CLOSECONNECTION_API_LATEST;
        close.LocalUserId=user;close.RemoteUserId=link.user;close.SocketId=&socket;
        EOS_P2P_CloseConnection(p2p,&close);
        if(hosting && sessionCreated) {
            EOS_Sessions_UnregisterPlayersOptions options{};options.ApiVersion=EOS_SESSIONS_UNREGISTERPLAYERS_API_LATEST;
            options.SessionName=sessionName.c_str();options.PlayersToUnregister=&link.user;options.PlayersToUnregisterCount=1;
            EOS_Sessions_UnregisterPlayers(sessions,&options,nullptr,[](const EOS_Sessions_UnregisterPlayersCallbackInfo*){});
        }
    }
    void ReadPackets() {
        for(int i=0;i<256;++i) {
            std::array<unsigned char,EOS_P2P_MAX_PACKET_SIZE> bytes{};
            EOS_P2P_ReceivePacketOptions options{};options.ApiVersion=EOS_P2P_RECEIVEPACKET_API_LATEST;
            options.LocalUserId=user;options.MaxDataSizeBytes=uint32_t(bytes.size());options.RequestedChannel=&Channel;
            EOS_ProductUserId remote=nullptr;EOS_P2P_SocketId socketId{};socketId.ApiVersion=EOS_P2P_SOCKETID_API_LATEST;
            uint8_t channel=0;uint32_t size=0;
            const auto result=EOS_P2P_ReceivePacket(p2p,&options,&remote,&socketId,&channel,bytes.data(),&size);
            if(result==EOS_EResult::EOS_NotFound)break;
            if(result!=EOS_EResult::EOS_Success){Fail("Recibir datos de EOS",result);return;}
            if(std::strcmp(socketId.SocketName,socket.SocketName)!=0 || channel!=Channel)continue;
            auto* link=Find(remote);
            if(!link || !size)continue;
            if(link->bytes.size()+size>MaxQueued){Drop(*link);continue;}
            link->bytes.insert(link->bytes.end(),bytes.begin(),bytes.begin()+size);
        }
    }
};

EOSRoom::EOSRoom():impl(std::make_unique<Impl>()) {}
EOSRoom::~EOSRoom()=default;
bool EOSRoom::Begin(const EOSConfig& config,const std::string& code,const std::string& freshSocket) {
    auto& self=*impl;
    self.Stop();self.error.clear();self.links.clear();self.nextLink=0;self.user=nullptr;self.host=nullptr;
    self.age=0;self.hosting=code.empty();self.sealed=false;self.userId.clear();
    std::string socketName=freshSocket;
    if(!self.hosting) {
        if(code.size()!=70 || code.substr(0,5)!="PK10." || code[37]!='.' || !Hex32(code.substr(5,32)) || !Hex32(code.substr(38))) {
            self.error="Código inválido. Copiá la invitación completa del anfitrión.";return false;
        }
        socketName=code.substr(38);
    }
    if(!Hex32(socketName)){self.error="No se pudo crear el identificador de sala.";return false;}
    if(!self.Initialize(config))return false;
    if(!self.hosting) {
        self.host=EOS_ProductUserId_FromString(code.substr(5,32).c_str());
        if(!EOS_ProductUserId_IsValid(self.host)){self.error="El código no identifica a un anfitrión válido.";return false;}
    }
    self.socket={};self.socket.ApiVersion=EOS_P2P_SOCKETID_API_LATEST;
    std::memcpy(self.socket.SocketName,socketName.c_str(),socketName.size()+1);
    self.sessionName="PK"+socketName;self.active=true;
    EOS_Connect_CreateDeviceIdOptions options{};options.ApiVersion=EOS_CONNECT_CREATEDEVICEID_API_LATEST;
    options.DeviceModel="Puchi Kart desktop";
    EOS_Connect_CreateDeviceId(self.connect,&options,self.Op(),[](const EOS_Connect_CreateDeviceIdCallbackInfo* data){
        auto& op=Impl::Finish(data->ClientData);auto& room=*op.self;
        if(!room.Current(op))return;
        if(data->ResultCode!=EOS_EResult::EOS_Success && data->ResultCode!=EOS_EResult::EOS_DuplicateNotAllowed){room.Fail("Identificar dispositivo",data->ResultCode);return;}
        room.Login();
    });
    return true;
}
void EOSRoom::Tick(double dt) {
    auto& self=*impl;
    if(!self.platform)return;
    EOS_Platform_Tick(self.platform);
    self.operations.erase(std::remove_if(self.operations.begin(),self.operations.end(),[](const auto& op){return op->done;}),self.operations.end());
    if(!self.active)return;
    self.age+=std::clamp(dt,0.,1.);
    if(!self.ready && self.age>60.){self.Fail("Tiempo de espera de EOS agotado",EOS_EResult::EOS_TimedOut);return;}
    if(self.user)self.ReadPackets();
    for(auto& link:self.links)if(!link.closed && !link.ready) {
        link.age+=std::clamp(dt,0.,1.);if(link.age>20.)self.Drop(link);
    }
}
void EOSRoom::Stop(){impl->Stop();}
bool EOSRoom::Ready() const{return impl->active && impl->ready;}
bool EOSRoom::Pending() const{return impl->active && !impl->ready;}
const std::string& EOSRoom::Error() const{return impl->error;}
const std::string& EOSRoom::Invitation() const{return impl->invitation;}
const std::string& EOSRoom::UserId() const{return impl->userId;}
bool EOSRoom::Hosting() const{return impl->hosting;}
int EOSRoom::Accept(){for(auto& link:impl->links)if(link.ready&&!link.taken&&!link.closed){link.taken=true;return link.id;}return -1;}
int EOSRoom::HostLink() const{return impl->hosting || impl->links.empty()?-1:impl->links.front().id;}
void EOSRoom::CloseLink(int id){if(auto* link=impl->Find(id))impl->Drop(*link);}
void EOSRoom::Seal(){
    auto& self=*impl;self.sealed=true;
    // Discard peers still registering as the grid was locked.
    for(auto& link:self.links)if(!link.taken&&!link.closed)self.Drop(link);
    if(self.hosting && self.sessionCreated && !self.sessionStarted) {
        self.sessionStarted=true;
        EOS_Sessions_StartSessionOptions options{};options.ApiVersion=EOS_SESSIONS_STARTSESSION_API_LATEST;
        options.SessionName=self.sessionName.c_str();
        EOS_Sessions_StartSession(self.sessions,&options,self.Op(),[](const EOS_Sessions_StartSessionCallbackInfo* data){
            auto& op=Impl::Finish(data->ClientData);auto& room=*op.self;
            if(room.Current(op) && data->ResultCode!=EOS_EResult::EOS_Success)room.Fail("Iniciar sala",data->ResultCode);
        });
    }
}
void EOSRoom::Reopen(){
    if(impl->active && impl->hosting && impl->sessionCreated)impl->sealed=false;
}
int EOSRoom::Send(int id,const unsigned char* data,int size) {
    auto& self=*impl;auto* link=self.Find(id);
    if(!self.active||!link||link->closed)return -1;
    if(!link->ready)return 0;
    const int amount=std::min(size,EOS_P2P_MAX_PACKET_SIZE);
    if(amount<=0)return 0;
    EOS_P2P_SendPacketOptions options{};options.ApiVersion=EOS_P2P_SENDPACKET_API_LATEST;
    options.LocalUserId=self.user;options.RemoteUserId=link->user;options.SocketId=&self.socket;options.Channel=Channel;
    options.DataLengthBytes=uint32_t(amount);options.Data=data;options.bAllowDelayedDelivery=EOS_TRUE;
    options.Reliability=EOS_EPacketReliability::EOS_PR_ReliableOrdered;options.bDisableAutoAcceptConnection=self.hosting?EOS_TRUE:EOS_FALSE;
    const auto result=EOS_P2P_SendPacket(self.p2p,&options);
    if(result==EOS_EResult::EOS_LimitExceeded)return 0;
    if(result!=EOS_EResult::EOS_Success){self.Drop(*link);return -1;}
    return amount;
}
int EOSRoom::Receive(int id,unsigned char* data,int capacity) {
    auto* link=impl->Find(id);
    if(!impl->active||!link||link->closed)return -1;
    const int size=std::min(capacity,int(link->bytes.size()));
    for(int i=0;i<size;++i){data[i]=link->bytes.front();link->bytes.pop_front();}
    return size;
}
}
