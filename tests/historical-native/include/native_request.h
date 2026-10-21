/* GPL-2.0-or-later. Finite v1 request parser; no effects or host-file access. */
#ifndef DOSBOX_NATIVE_REQUEST_H
#define DOSBOX_NATIVE_REQUEST_H
#include "live_request.h"
#include <initializer_list>
namespace NativeInput {
class RequestParser {
    enum class Type { Object, Array, String, Integer, Boolean, Null };
    struct Node {Type type=Type::Null;int child=-1,next=-1;const char *text=nullptr;uint32_t number=0;bool boolean=false,negative=false;};
    Node nodes_[256];unsigned nodes_used_=0;
    char strings_[2049];size_t strings_used_=0;
    const unsigned char *input_=nullptr;size_t length_=0,pos_=0;
    bool valid_=true;
    void ws(){while(pos_<length_ && (input_[pos_]==' '||input_[pos_]=='\t'||input_[pos_]=='\r'||input_[pos_]=='\n'))++pos_;}
    bool eat(unsigned char c){ws();if(pos_==length_||input_[pos_]!=c)return false;++pos_;return true;}
    int alloc(Type type){if(nodes_used_==256){valid_=false;return -1;}int n=int(nodes_used_++);nodes_[n]=Node();nodes_[n].type=type;return n;}
    bool append(unsigned char c){if(strings_used_==sizeof(strings_)){valid_=false;return false;}strings_[strings_used_++]=char(c);return true;}
    int hex(){if(pos_==length_)return -1;unsigned char c=input_[pos_++];if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
    bool unit(uint32_t &u){u=0;for(unsigned i=0;i<4;i++){int h=hex();if(h<0)return false;u=u*16+unsigned(h);}return true;}
    bool unicode(uint32_t u){
        // Embedded NUL rejected: not representable by bounded public identifiers/fields.
        if(!u)return false;
        if(u<128)return append(static_cast<unsigned char>(u));
        if(u<2048)return append(uint8_t(0xc0|(u>>6)))&&append(uint8_t(0x80|(u&63)));
        if(u<65536)return append(uint8_t(0xe0|(u>>12)))&&append(uint8_t(0x80|((u>>6)&63)))&&append(uint8_t(0x80|(u&63)));
        return append(uint8_t(0xf0|(u>>18)))&&append(uint8_t(0x80|((u>>12)&63)))&&append(uint8_t(0x80|((u>>6)&63)))&&append(uint8_t(0x80|(u&63)));
    }
    const char *string(){
        if(!eat('"')){valid_=false;return nullptr;}size_t start=strings_used_;
        while(pos_<length_){unsigned char c=input_[pos_++];
            if(c=='"'){if(!append(0))return nullptr;return strings_+start;}
            if(c<32){valid_=false;return nullptr;}
            if(c=='\\'){
                if(pos_==length_){valid_=false;return nullptr;}c=input_[pos_++];
                if(c=='u'){
                    uint32_t u;if(!unit(u)){valid_=false;return nullptr;}
                    if(u>=0xd800&&u<=0xdbff){
                        if(pos_+2>length_||input_[pos_]!='\\'||input_[pos_+1]!='u'){valid_=false;return nullptr;}pos_+=2;
                        uint32_t low;if(!unit(low)||low<0xdc00||low>0xdfff){valid_=false;return nullptr;}
                        u=0x10000+((u-0xd800)<<10)+(low-0xdc00);
                    }else if(u>=0xdc00&&u<=0xdfff){valid_=false;return nullptr;}
                    if(!unicode(u)){valid_=false;return nullptr;}continue;
                }
                switch(c){case '"':case '\\':case '/':break;case 'b':c=8;break;case 'f':c=12;break;case 'n':c=10;break;case 'r':c=13;break;case 't':c=9;break;default:valid_=false;return nullptr;}
                if(!append(c))return nullptr;
            }else if(c>=128){
                uint32_t u;unsigned more;uint32_t min;
                if(c>=0xc2&&c<=0xdf){u=c&31;more=1;min=128;}
                else if(c>=0xe0&&c<=0xef){u=c&15;more=2;min=2048;}
                else if(c>=0xf0&&c<=0xf4){u=c&7;more=3;min=65536;}
                else {valid_=false;return nullptr;}
                for(unsigned i=0;i<more;i++){if(pos_==length_ || (input_[pos_]&0xc0)!=0x80){valid_=false;return nullptr;}u=(u<<6)|(input_[pos_++]&63);}
                if(u<min||u>0x10ffff||(u>=0xd800&&u<=0xdfff)||!unicode(u)){valid_=false;return nullptr;}
            }else if(!append(c))return nullptr;
        }valid_=false;return nullptr;
    }
    int value(unsigned depth){
        ws();if(!valid_||depth>8||pos_==length_){valid_=false;return -1;}
        unsigned char c=input_[pos_];
        if(c=='{'||c=='['){bool object=c=='{';++pos_;int n=alloc(object?Type::Object:Type::Array);if(n<0)return -1;
            int tail=-1;ws();if(eat(object?'}':']'))return n;
            do{
                int key=-1;
                if(object){const char *text=string();if(!text||!eat(':')){valid_=false;return -1;}
                    for(int k=nodes_[n].child;k>=0;k=nodes_[nodes_[k].child].next)if(!strcmp(nodes_[k].text,text)){valid_=false;return -1;}
                    key=alloc(Type::String);if(key<0)return -1;nodes_[key].text=text;
                }
                int item=value(depth+1);if(item<0)return -1;
                int entry=object?key:item;if(object)nodes_[key].child=item;
                if(tail<0)nodes_[n].child=entry;else nodes_[tail].next=entry;
                // For objects chain through values to separate value/key links.
                tail=object?item:item;
            }while(eat(','));
            if(!eat(object?'}':']')){valid_=false;return -1;}return n;
        }
        if(c=='"'){const char *text=string();if(!text)return -1;int n=alloc(Type::String);if(n>=0)nodes_[n].text=text;return n;}
        for(const char *word: {"true","false","null"}){
            size_t len=strlen(word);if(pos_+len<=length_&&!memcmp(input_+pos_,word,len)){
                pos_+=len;int n=alloc(word[0]=='n'?Type::Null:Type::Boolean);if(n>=0)nodes_[n].boolean=word[0]=='t';return n;
            }
        }
        bool negative=c=='-';if(negative){++pos_;if(pos_==length_){valid_=false;return -1;}c=input_[pos_];}
        if(c<'0'||c>'9'){valid_=false;return -1;}uint32_t number=0;bool zero=c=='0';unsigned digits=0;
        while(pos_<length_&&input_[pos_]>='0'&&input_[pos_]<='9'){
            unsigned d=input_[pos_++]-'0';if((zero&&digits)||number>(UINT32_MAX-d)/10){valid_=false;return -1;}number=number*10+d;++digits;
        }
        int n=alloc(Type::Integer);if(n>=0){nodes_[n].number=number;nodes_[n].negative=negative;}return n;
    }
    int field(int object,const char *name) const {
        if(object<0||nodes_[object].type!=Type::Object)return -1;
        for(int k=nodes_[object].child;k>=0;k=nodes_[nodes_[k].child].next)if(!strcmp(nodes_[k].text,name))return nodes_[k].child;
        return -1;
    }
    unsigned fields(int object) const {if(object<0||nodes_[object].type!=Type::Object)return UINT_MAX;unsigned count=0;for(int k=nodes_[object].child;k>=0;k=nodes_[nodes_[k].child].next)++count;return count;}
    const char *text(int n) const {return n>=0&&nodes_[n].type==Type::String?nodes_[n].text:nullptr;}
    bool number(int n,uint32_t &out) const {if(n<0||nodes_[n].type!=Type::Integer||nodes_[n].negative)return false;out=nodes_[n].number;return true;}
public:
    static bool identifier(const char *s){return task_identifier(s);}
public:
    Error parse(const char *line,size_t length,Request &request){
        request=Request();nodes_used_=0;strings_used_=0;pos_=0;valid_=true;
        input_=reinterpret_cast<const unsigned char *>(line);length_=length;
        if(!line||length>2048)return Error::BadRequest;
        int root=value(0);ws();if(!valid_||root<0||pos_!=length)return Error::BadRequest;
        uint32_t version;if(fields(root)!=4||!number(field(root,"v"),version)||version!=1)return Error::BadRequest;
        const char *id=text(field(root,"id")),*op=text(field(root,"op"));int args=field(root,"args");
        if(!identifier(id)||!op||args<0||nodes_[args].type!=Type::Object)return Error::BadRequest;
        strcpy(request.id,id);
        if(!strcmp(op,"input"))request.op=Operation::Input;
        else if(!strcmp(op,"capture"))request.op=Operation::Capture;
        else if(!strcmp(op,"poll"))request.op=Operation::Poll;
        else if(!strcmp(op,"cancel"))request.op=Operation::Cancel;
        else if(!strcmp(op,"ack"))request.op=Operation::Ack;
        else if(!strcmp(op,"release"))request.op=Operation::Release;
        else return Error::BadRequest;
        if(request.op==Operation::Release)return fields(args)==0?Error::None:Error::BadRequest;
        if(request.op==Operation::Poll||request.op==Operation::Cancel||request.op==Operation::Ack){
            const char *target=text(field(args,"target"));if(fields(args)!=1||!target)return Error::BadRequest;
            if(!identifier(target)&&!(request.op==Operation::Poll&&!strcmp(target,"@cleanup")))return Error::BadRequest;
            strcpy(request.target,target);return Error::None;
        }
        if(!number(field(args,"deadline_ms"),request.deadline_ms)||request.deadline_ms<1||request.deadline_ms>2000)return Error::BadRequest;
        if(request.op==Operation::Capture)return fields(args)==1?Error::None:Error::BadRequest;
        int array=field(args,"events");if(fields(args)!=2||array<0||nodes_[array].type!=Type::Array)return Error::BadRequest;
        for(int n=nodes_[array].child;n>=0;n=nodes_[n].next){
            if(request.count==16)return Error::BadRequest;
            auto &e=request.events[request.count];
            const char *kind=text(field(n,"kind"));if(!kind||!number(field(n,"after_ms"),e.after_ms)||e.after_ms>1000||
                (request.count&&e.after_ms<request.events[request.count-1].after_ms))return Error::BadRequest;
            if(!strcmp(kind,"key")||!strcmp(kind,"button")){
                if(fields(n)!=4)return Error::BadRequest;
                int down=field(n,"down");if(down<0||nodes_[down].type!=Type::Boolean)return Error::BadRequest;e.down=nodes_[down].boolean;
                if(!strcmp(kind,"button")){uint32_t button;if(!number(field(n,"button"),button))return Error::BadRequest;if(button>2)return Error::Unsupported;e.index=KeyCount+button;}
                else {const char *name=text(field(n,"key"));if(!name)return Error::BadRequest;
                    if(!key_index(name,e.index))return Error::Unsupported;
                }
            }else if(!strcmp(kind,"motion")){
                if(fields(n)!=5)return Error::BadRequest;
                const char *mode=text(field(n,"mode"));if(!mode)return Error::BadRequest;
                if(!strcmp(mode,"relative")) {
                    int x=field(n,"x"),y=field(n,"y");
                    if(x<0||y<0||nodes_[x].type!=Type::Integer||nodes_[y].type!=Type::Integer||
                        nodes_[x].number>4096||nodes_[y].number>4096)return Error::BadRequest;
                    return Error::Unsupported;
                }
                if(strcmp(mode,"viewport"))return Error::BadRequest;
                if(!number(field(n,"x"),e.x)||!number(field(n,"y"),e.y)||e.x>65535||e.y>65535)return Error::BadRequest;
                e.kind=Event::Kind::Viewport;
            }else return Error::BadRequest;
            ++request.count;
        }
        return request.count?Error::None:Error::BadRequest;
    }
};
}
#endif
