#include "unit.h"
#include "authoring/generatedauthorids.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
#include <future>
#include <cfenv>
UNIT_SUITE(generatedAuthorIds)
{
    QString why;auto design=Fluid::loadTemplate(Fluid::templateLibrary().first().resource,&why);
    u.check(bool(design),"template fixture loads: "+why);if(!design)return;
    const auto first=Fluid::emitDatafile(Fluid::generate(*design));
    u.check(first==Fluid::emitDatafile(Fluid::generate(*design)),"same immutable design generates exact bytes twice");
    auto worker=std::async(std::launch::async,[d=*design]{return Fluid::emitDatafile(Fluid::generate(d));});
    u.check(first==worker.get(),"worker and caller generation have identical identities");
    auto changed=*design;changed.name+=" changed";
    u.check(first!=Fluid::emitDatafile(Fluid::generate(changed)),"different immutable input gets a different generated graph identity");
    const auto manual=Authoring::newAuthorId();
    u.check(Authoring::isAuthorId(manual)&&manual!=Authoring::newAuthorId(),"manual authoring retains fresh valid identities");
    QString a,b,c,expectedA,expectedC;
    {Authoring::ScopedGeneratedAuthorIds outer("outer");a=Authoring::newAuthorId();{Authoring::ScopedGeneratedAuthorIds inner("inner");b=Authoring::newAuthorId();}c=Authoring::newAuthorId();}
    {Authoring::ScopedGeneratedAuthorIds outer("outer");expectedA=Authoring::newAuthorId();expectedC=Authoring::newAuthorId();}
    u.check(a==expectedA&&c==expectedC&&a!=b&&b!=c&&a!=c,"nested generation restores independent identity sequences");
}
UNIT_SUITE(generatorEnvironment)
{
    QString why;auto d=Fluid::loadTemplate(Fluid::templateLibrary().last().resource,&why);
    u.check(bool(d),"zero-vane fixture loads: "+why);if(!d)return;
#if defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
    std::fenv_t saved;std::fegetenv(&saved);std::fesetround(FE_TONEAREST);
    auto control=[](){unsigned short word;asm volatile("fnstcw %0":"=m"(word));return word;};
    auto precision=[&](unsigned short bits){unsigned short word=(control()&~0x0300u)|bits;asm volatile("fldcw %0"::"m"(word));return word;};
    const auto host53=precision(0x0200);const auto a=Fluid::generate(*d);const auto after53=control();
    const auto host64=precision(0x0300);const auto b=Fluid::generate(*d);const auto after64=control();
    std::fesetenv(&saved);
    auto volume=[](const Fluid::GeneratedStudy &g){for(const auto &p:g.model.parameters)if(p.name=="fluid_tank_volume")return p.value;return QString();};
    u.check(!volume(a).isEmpty()&&volume(a)==volume(b),"tank volume independent of host x87 precision: "+volume(a)+" vs "+volume(b));
    u.check(Fluid::emitDatafile(a)==Fluid::emitDatafile(b),"same zero-vane design has exact bytes under both host precisions");
    u.check(host53==after53&&host64==after64,"generation preserves caller floating-point controls");
#else
    u.check(Fluid::emitDatafile(Fluid::generate(*d))==Fluid::emitDatafile(Fluid::generate(*d)),"same zero-vane design repeats exact bytes");
#endif
}
UNIT_SUITE(generatorRounding)
{
    QString why;auto d=Fluid::loadTemplate(Fluid::templateLibrary().first().resource,&why);
    u.check(bool(d),"rounding fixture loads: "+why);if(!d)return;
    std::fenv_t saved;std::fegetenv(&saved);
    std::fesetround(FE_DOWNWARD);const auto a=Fluid::emitDatafile(Fluid::generate(*d));const int afterDown=std::fegetround();
    std::fesetround(FE_UPWARD);const auto b=Fluid::emitDatafile(Fluid::generate(*d));const int afterUp=std::fegetround();
    std::fesetenv(&saved);
    u.check(a==b,"same design has exact bytes under opposite caller rounding modes");
    u.check(afterDown==FE_DOWNWARD&&afterUp==FE_UPWARD,"generation restores caller rounding mode");
}
