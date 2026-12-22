#pragma once
#include "ShipBlueprintData.h"
#include "DynamicForms.h"
#include "DynamicFormsEngine.h"
#include "Util/EditorIDIndex.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESFile.h"
#include <array>
#include <vector>

// Only the bonded vessel owns a Blueprint_Component. Never pass the creature,
// its skeleton, or a placed exterior reference to the component copier.
namespace SWP::Hull {
    namespace DF=SFCF::DynamicForms;
    namespace Index=SFCF::EditorIDIndex;
    using Form=RE::TESForm;
    using Ptr=std::uintptr_t;
    constexpr auto owner="LivingEggHull";
    constexpr auto plugin="MadScience_Biometal.esm";
    inline bool supported(){
        const auto base=REX::FModule::GetExecutingModule().GetBaseAddress();
        return REL::ID(42187).address()==base+0x45e610 &&
               REL::ID(42193).address()==base+0x45eb30 &&
               REL::ID(42198).address()==base+0x45f140 &&
               REL::ID(37938).address()==base+0x34aba0 &&
               REL::ID(42165).address()==base+0x45b5c0 &&
               REL::ID(59596).address()==base+0xa08e20 &&
               REL::ID(47393).address()==base+0x5ddbd0;
    }
    inline Form* preset(int id){
        return id>=0x140 && id<=0x15d ? Form::LookupByID(Index::RuntimeFormID(plugin,id)) : nullptr;
    }
    struct Layer {
        RE::BSFixedString key;
        std::array<Word,10> values;
        Word next,index;
    };
    struct Table {
        std::array<std::byte,48> scratch;
        Layer* slots;
        size_t capacity,free,last;
    };
    struct Row {
        std::array<Word,17> state;
        Table table;
        Ptr module,extra;
    };
    using Block=std::array<Word,6>;
    template<class T> struct List {
        Word count,capacity;
        T* data;
        bool sane() const {return count<=4096 && count<=capacity && (!count || data);}
    };
    struct Blueprint {
        Ptr vt,context;
        RE::BSFixedString name;
        List<Row> parts;
        List<Block> blocks;
        Word next;
        std::uint8_t flags;
    };
    struct Guns {Ptr vt; std::array<Word,3> groups;};
    static_assert(sizeof(Blueprint)==64 && offsetof(Blueprint,parts)==24 && offsetof(Blueprint,next)==56);
    static_assert(sizeof(Row)==168 && offsetof(Row,module)==152 && sizeof(Layer)==56);
    template<class T> struct View {
        void* pair[2]{};
        T* p{};
        View(Form* f,const char* component,Word vt){
            RE::BSFixedString key(component);
            reinterpret_cast<void(*)(Form*,void**,Ptr,const RE::BSFixedString*)>(
                REL::ID(47393).address())(f,pair,0,&key);
            if(pair[0] && *static_cast<Ptr*>(pair[0])==REL::ID(vt).address()) p=static_cast<T*>(pair[0]);
        }
        View(const View&)=delete;
        ~View(){if(pair[1]) reinterpret_cast<void(*)(void**)>(REL::ID(37938).address())(&pair[1]);}
    };
    struct Components {
        View<Blueprint> bp;
        View<Guns> guns;
        explicit Components(Form* f):bp(f,"Blueprint_Component",396438),
            guns(f,"BGSSpaceshipWeaponBindings_Component",396324){}
    };

    // Resolve both packed IDs and linked pointers. Store only plugin-relative IDs.
    inline Json describe(Ptr value){
        if(!value || value==1) return nullptr;
        auto* f=value&1 ? Form::LookupByID(static_cast<Word>(value>>1)) : reinterpret_cast<Form*>(value);
        auto* handler=RE::TESDataHandler::GetSingleton();
        if(!handler || !f || f->IsCreated()) return false;
        const Word id=f->GetFormID(),slot=id>>24;
        const Word mask=slot==0xfe ? 0xfff : slot==0xfd ? 0xffff : 0xffffff;
        const auto& files=handler->compiledFileCollection;
        for(const auto* list:{&files.files,&files.mediumFiles,&files.smallFiles}){
            for(auto* file:*list){
                if(!file) continue;
                if(slot==0xfe ? file->smallIndex!=((id>>12)&4095) :
                    slot==0xfd ? file->mediumIndex!=((id>>16)&255) : file->compileIndex!=slot) continue;
                if(Index::RuntimeFormID(file->fileName,id&mask)==id)
                    return Json{{"plugin",std::string(file->fileName)},{"local",id&mask},{"type",static_cast<Word>(f->GetFormType())}};
            }
        }
        return false;
    }
    inline Form* resolve(const Json& ref){
        if(ref.is_null()) return nullptr;
        auto* f=Form::LookupByID(Index::RuntimeFormID(ref.at("plugin").get<std::string>(),ref.at("local").get<Word>()));
        return f && !f->IsCreated() && static_cast<Word>(f->GetFormType())==ref.at("type") ? f : nullptr;
    }
    inline Json capture(Form* f){
        if(!f || f->GetFormType()!=RE::FormType::kGBFM || !supported()) return {};
        Components c(f);
        const auto* bp=c.bp.p;
        if(!bp || !bp->parts.sane() || !bp->parts.count || !bp->blocks.sane() || (c.guns.pair[0] && !c.guns.p)) return {};
        Json out={{"format",1},{"name",std::string(bp->name.c_str())},{"flags",bp->flags},{"next",bp->next},
            {"parts",Json::array()},{"blocks",Json::array()},{"guns",nullptr}};
        if(c.guns.p) out["guns"]=c.guns.p->groups;
        for(Word i=0;i<bp->blocks.count;++i) out["blocks"].push_back(bp->blocks.data[i]);
        for(Word i=0;i<bp->parts.count;++i){
            const auto& r=bp->parts.data[i];
            const auto& t=r.table;
            if(t.capacity>4096 || t.free>t.capacity || (t.capacity && !t.slots)) return {};
            Json paint=Json::object();
            for(size_t j=0;j<t.capacity;++j){
                const auto& v=t.slots[j];
                if(v.next!=UINT32_MAX) paint[v.key.c_str()]=v.values;
            }
            if(paint.size()!=t.capacity-t.free) return {};
            out["parts"].push_back({{"state",r.state},{"module",describe(r.module)},{"extra",describe(r.extra)},{"paint",std::move(paint)}});
        }
        return valid(out) ? out : Json{};
    }
    // The engine owns the hash slots. The native deep copy retains its own
    // strings and arrays, so temporary tables can be destroyed immediately.
    struct Temporary {
        std::vector<Row> rows;
        ~Temporary(){
            for(auto& r:rows) if(r.table.capacity)
                reinterpret_cast<void(*)(Table*)>(REL::ID(42187).address())(&r.table);
        }
    };
    inline bool apply(Form* f,const Json& payload){
        if(DF::InEarlyRestore()) return true;
        if(!supported() || !f || !f->IsCreated() || f->GetFormType()!=RE::FormType::kGBFM) return false;
        auto* base=preset(payload.value("eggPreset",0));
        const auto& data=payload.at("layout");
        if(!base || !valid(data)) return false;
        Components target(f),original(base);
        auto* dest=target.bp.p;
        if(!dest || !original.bp.p || dest==original.bp.p || dest->parts.data==original.bp.p->parts.data ||
            target.bp.pair[1] || (target.guns.pair[0] && !target.guns.p)) return false;
        if(!data.at("guns").is_null() && (!target.guns.p || target.guns.p==original.guns.p || target.guns.pair[1])) return false;
        Temporary temp;
        temp.rows.resize(data.at("parts").size());
        size_t i=0;
        for(const auto& part:data.at("parts")){
            auto& row=temp.rows[i++];
            auto* mod=resolve(part.at("module"));
            auto* extra=resolve(part.at("extra"));
            if(!mod || mod->GetFormType()!=RE::FormType::kGBFM || (!extra && !part.at("extra").is_null())) return false;
            row.module=reinterpret_cast<Ptr>(mod);
            row.extra=reinterpret_cast<Ptr>(extra);
            part.at("state").get_to(row.state);
            auto& table=row.table;
            for(const auto& [key,color]:part.at("paint").items()){
                Layer layer{RE::BSFixedString(key.c_str()),color.get<std::array<Word,10>>(),0,0};
                auto at=table.capacity;
                if(!reinterpret_cast<bool(*)(Table*,size_t*,Layer*)>(REL::ID(42193).address())(&table,&at,&layer)) return false;
                reinterpret_cast<void(*)(Layer*,Layer*)>(REL::ID(42198).address())(table.slots+at,&layer);
            }
        }
        auto blocks=data.at("blocks").get<std::vector<Block>>();
        const auto n=static_cast<Word>(temp.rows.size()),m=static_cast<Word>(blocks.size());
        Blueprint source{dest->vt,dest->context,RE::BSFixedString(data.at("name").get<std::string>().c_str()),
            {n,n,temp.rows.data()},{m,m,blocks.data()},data.at("next").get<Word>(),data.at("flags").get<std::uint8_t>()};
        reinterpret_cast<void(*)(Blueprint*,Form*,Blueprint*)>(REL::ID(42165).address())(dest,f,&source);
        if(target.guns.p && !data.at("guns").is_null()) data.at("guns").get_to(target.guns.p->groups);
        Index::SetAlias(f->GetFormID(),base->GetFormID());
        return capture(f)==data;
    }
    inline void install(){
        if(!supported()) return;
        DF::Engine::RegisterCheckedCopier(RE::FormType::kGBFM,[](Form* to,Form* from){
            if(!from || !to || to==from || (*reinterpret_cast<Ptr**>(from))[0x49]!=REL::ID(59596).address()) return false;
            for(int i=0x140;i<=0x15d;++i) if(from==preset(i)){
                to->Copy(from);
                return true;
            }
            return false;
        });
        DF::RegisterOwner(owner,[](Form* f,const Json& payload){
            try{return apply(f,payload);}catch(const std::exception&){return false;}
        });
        DF::RegisterLifetime(owner,[](Form*,std::string_view){return true;});
    }
    inline Form* prepare(const Json& egg,int cycle){
        const int id=egg.at("preset").get<int>();
        auto* base=preset(id);
        if(!base || !egg.contains("shipbuilder")) return base;
        const auto& layout=egg.at("shipbuilder");
        if(!valid(layout) || !supported()) return nullptr;
        if(capture(base)==layout) return base;
        if(!DF::Available()) return nullptr;
        const auto key=egg.at("token").get<std::string>()+"-"+std::to_string(cycle);
        Json payload={{"eggPreset",id},{"layout",layout}};
        if(auto* existing=DF::Find(owner,key))
            return DF::Data(existing)==payload && capture(existing)==layout ? existing : nullptr;
        auto* clone=DF::Create(owner,base,payload,key);
        if(!clone) return nullptr;
        try{
            if(apply(clone,payload)) return clone;
        }catch(...){
            DF::Dispose(clone);
            throw;
        }
        DF::Dispose(clone);
        return nullptr;
    }
}
