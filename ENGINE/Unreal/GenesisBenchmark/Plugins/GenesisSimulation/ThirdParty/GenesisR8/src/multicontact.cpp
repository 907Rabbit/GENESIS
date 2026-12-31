#include "multicontact/multicontact.hpp"
#include "frozen_solver.hpp"
#include "frozen_checked_arithmetic.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace genesis::multicontact {
namespace {
namespace B = ::genesis::frozen3b;
using Z = ::genesis::frozen3b::checked::Integer;

std::atomic<std::uint64_t> g_certificate_attempts{0}, g_certificate_accepted{0},
    g_certificate_rejected{0}, g_certificate_unsupported{0}, g_public_calls{0},
    g_published{0}, g_accepted_public_calls{0}, g_rejected_public_calls{0},
    g_zero_interaction_checks{0}, g_structural_failures{0}, g_preservation_failures{0},
    g_injected_failures{0}, g_natural_failures{0}, g_partial_rejections{0},
    g_shared_validator_invocations{0}, g_shared_validator_accepts{0},
    g_shared_validator_rejects{0}, g_final_structural_checks{0},
    g_final_component_momentum_checks{0}, g_final_energy_checks{0},
    g_final_no_response_checks{0}, g_final_optimality_checks{0},
    g_discarded_populated_candidates{0}, g_rejected_responses_checked{0},
    g_rejections_with_empty_physical_arrays{0}, g_rejections_retaining_physical_arrays{0};
std::atomic<std::uint64_t> g_profile_input_preparation_ns{0}, g_profile_candidate_generation_ns{0},
    g_profile_output_assembly_ns{0}, g_profile_structural_validation_ns{0},
    g_profile_shared_physical_validation_ns{0}, g_profile_optimality_certification_ns{0},
    g_profile_diagnostic_conversion_ns{0};
using ProfileClock = std::chrono::steady_clock;
std::uint64_t profile_elapsed(ProfileClock::time_point start) {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(ProfileClock::now() - start).count());
}
thread_local bool g_injected_publication = false;

struct Dyadic { Z n{}; int e=0; bool valid=true; };
struct Rational { Z n{}; Z d{}; int e=0; bool valid=true; };
struct Approximation { double value=0.0; Result::DiagnosticDisposition disposition=Result::DiagnosticDisposition::UnsupportedConversion; };
enum class ValidationFailure { None, Structural, Preservation };

Z word(std::uint64_t v) { Z z; z.limb[0]=v; return z; }
Dyadic bad_dy() { Dyadic x; x.valid=false; x.n.valid=false; return x; }
Rational bad_rat() { Rational x; x.valid=false; x.n.valid=false; x.d.valid=false; return x; }

Dyadic exact_binary(double v) {
    const auto bits=std::bit_cast<std::uint64_t>(v); const bool neg=(bits>>63)!=0;
    const auto frac=bits&((std::uint64_t{1}<<52)-1);
    const unsigned exp=static_cast<unsigned>((bits>>52)&0x7ff);
    if(exp==0x7ff) return bad_dy();
    std::uint64_t sig=0; int shift=0;
    if(exp==0) { sig=frac; shift=-1074; }
    else { sig=(std::uint64_t{1}<<52)|frac; shift=static_cast<int>(exp)-1023-52; }
    Dyadic out; out.n=word(sig); out.n.negative=neg&&sig!=0; out.e=shift; return out;
}

Dyadic add(const Dyadic&a,const Dyadic&b) {
    if(!a.valid||!b.valid) return bad_dy();
    const int e=std::min(a.e,b.e);
    auto an=::genesis::frozen3b::checked::shift_left(a.n,static_cast<std::size_t>(a.e-e));
    auto bn=::genesis::frozen3b::checked::shift_left(b.n,static_cast<std::size_t>(b.e-e));
    Dyadic o; o.n=Z::add(an,bn); o.e=e; o.valid=o.n.valid; return o.valid?o:bad_dy();
}
Dyadic neg(Dyadic a) { if(a.valid&&!a.n.zero()) a.n.negative=!a.n.negative; return a; }
Dyadic sub(const Dyadic&a,const Dyadic&b) { return add(a,neg(b)); }
Dyadic mul(const Dyadic&a,const Dyadic&b) {
    if(!a.valid||!b.valid) return bad_dy();
    Dyadic o; o.n=Z::multiply(a.n,b.n); o.e=a.e+b.e; o.valid=o.n.valid; return o.valid?o:bad_dy();
}
bool zero(const Dyadic&a) { return a.valid&&a.n.zero(); }
bool negative(const Dyadic&a) { return a.valid&&!a.n.zero()&&a.n.negative; }
Rational from_dy(const Dyadic&a) { if(!a.valid) return bad_rat(); Rational o; o.n=a.n; o.d=word(1); o.e=a.e; return o; }

Rational add_rat(const Rational&a,const Rational&b) {
    if(!a.valid||!b.valid) return bad_rat();
    const int e=std::min(a.e,b.e);
    auto an=::genesis::frozen3b::checked::shift_left(a.n,static_cast<std::size_t>(a.e-e));
    auto bn=::genesis::frozen3b::checked::shift_left(b.n,static_cast<std::size_t>(b.e-e));
    Rational o; o.n=Z::add(Z::multiply(an,b.d),Z::multiply(bn,a.d));
    o.d=Z::multiply(a.d,b.d); o.e=e; o.valid=o.n.valid&&o.d.valid&&!o.d.zero(); return o.valid?o:bad_rat();
}
Rational divide_dyadic(const Dyadic&n,const Dyadic&d) {
    if(!n.valid||!d.valid||d.n.zero()) return bad_rat();
    Rational o; o.n=n.n; o.d=d.n; o.d.negative=false; if(d.n.negative&&!o.n.zero()) o.n.negative=!o.n.negative; o.e=n.e-d.e; return o;
}
Rational divide_rat(const Rational&a,const Rational&b) {
    if(!a.valid||!b.valid||!a.d.valid||!b.d.valid||a.d.zero()||b.d.zero()||b.n.zero()) return bad_rat();
    Rational o; o.n=Z::multiply(a.n,b.d); o.d=Z::multiply(a.d,b.n); o.e=a.e-b.e;
    if(o.d.negative) { o.d.negative=false; if(!o.n.zero()) o.n.negative=!o.n.negative; }
    o.valid=o.n.valid&&o.d.valid&&!o.d.zero(); return o.valid?o:bad_rat();
}
Rational half(Rational a) { if(a.valid) --a.e; return a; }
Rational shift(Rational a,int e) { if(a.valid) a.e+=e; return a; }
bool zero(const Rational&a) { return a.valid&&a.d.valid&&!a.d.zero()&&a.n.zero(); }

ExactComparisonStatus compare_status(const Rational&a,const Rational&b) {
    if(!a.valid||!b.valid||!a.n.valid||!b.n.valid||!a.d.valid||!b.d.valid||a.d.zero()||b.d.zero()) return ExactComparisonStatus::Unsupported;
    Z an=a.n, ad=a.d, bn=b.n, bd=b.d;
    if(ad.negative) { ad.negative=false; if(!an.zero()) an.negative=!an.negative; }
    if(bd.negative) { bd.negative=false; if(!bn.zero()) bn.negative=!bn.negative; }
    const int sa=an.zero()?0:(an.negative?-1:1), sb=bn.zero()?0:(bn.negative?-1:1);
    if(sa!=sb) return sa<sb?ExactComparisonStatus::Less:ExactComparisonStatus::Greater;
    if(sa==0) return ExactComparisonStatus::Equal;
    const int e=std::min(a.e,b.e);
    an=::genesis::frozen3b::checked::shift_left(an,static_cast<std::size_t>(a.e-e));
    bn=::genesis::frozen3b::checked::shift_left(bn,static_cast<std::size_t>(b.e-e));
    if(!an.valid||!bn.valid) return ExactComparisonStatus::Unsupported;
    const Z left=Z::multiply(an,bd), right=Z::multiply(bn,ad);
    if(!left.valid||!right.valid) return ExactComparisonStatus::Unsupported;
    const int cmp=left.compare(right);
    return cmp==0?ExactComparisonStatus::Equal:(cmp<0?ExactComparisonStatus::Less:ExactComparisonStatus::Greater);
}
int compare(const Rational&a,const Rational&b) { const auto s=compare_status(a,b); return s==ExactComparisonStatus::Less?-1:s==ExactComparisonStatus::Equal?0:1; }
Rational abs_rat(Rational a) { if(a.valid) a.n.negative=false; return a; }

std::pair<long double,int> normalized_integer(const Z&z) {
    std::string h=z.hex(); if(h.rfind("-0x",0)==0) h=h.substr(3); else if(h.rfind("0x",0)==0) h=h.substr(2);
    const std::size_t take=std::min<std::size_t>(h.size(),16); long double m=0.0L;
    for(std::size_t i=0;i<take;++i) { const char c=h[i]; const unsigned v=c<='9'?static_cast<unsigned>(c-'0'):static_cast<unsigned>(c>='a'?c-'a'+10:c-'A'+10); m=m*16.0L+v; }
    return {m,static_cast<int>((h.size()-take)*4)};
}
Approximation approximate(const Rational&r) {
    if(!r.valid||!r.d.valid||r.d.zero()||!r.n.valid) return {std::numeric_limits<double>::quiet_NaN(),Result::DiagnosticDisposition::UnsupportedConversion};
    if(r.n.zero()) return {0.0,Result::DiagnosticDisposition::ExactZero};
    const auto n=normalized_integer(r.n), d=normalized_integer(r.d);
    long double x=n.first/d.first; x=std::ldexp(x,n.second-d.second+r.e); if(r.n.negative) x=-x;
    if(!std::isfinite(x)||std::abs(x)>static_cast<long double>((std::numeric_limits<double>::max)())) return {std::numeric_limits<double>::quiet_NaN(),Result::DiagnosticDisposition::Overflow};
    if(x==0.0L) return {0.0,Result::DiagnosticDisposition::UnderflowToZero};
    const double out=static_cast<double>(x);
    if(!std::isfinite(out)) return {std::numeric_limits<double>::quiet_NaN(),Result::DiagnosticDisposition::Overflow};
    if(out==0.0) return {0.0,Result::DiagnosticDisposition::UnderflowToZero};
    return {out,Result::DiagnosticDisposition::FiniteRounded};
}

B::Input to_baseline(const Input&in) { B::Input o; for(const auto&b:in.bodies) o.bodies.push_back({b.id,static_cast<B::BodyKind>(b.kind),b.mass,{b.velocity.x,b.velocity.y,b.velocity.z},b.active}); for(const auto&c:in.contacts) o.contacts.push_back({c.a,c.b,{c.normal.x,c.normal.y,c.normal.z}}); return o; }
bool same_bits(double a,double b) { return std::bit_cast<std::uint64_t>(a)==std::bit_cast<std::uint64_t>(b); }
bool finite_body(const Body&b) { return std::isfinite(b.mass)&&std::isfinite(b.velocity.x)&&std::isfinite(b.velocity.y)&&std::isfinite(b.velocity.z); }
void note_failure(ValidationFailure failure) { if(failure==ValidationFailure::Structural) ++g_structural_failures; if(failure==ValidationFailure::Preservation) ++g_preservation_failures; if(g_injected_publication) ++g_injected_failures; else ++g_natural_failures; }
void reject(Result&o,Status s,const std::string&d) { ++g_rejected_responses_checked; const bool populated=!o.bodies.empty()||!o.impulses.empty()||!o.island_certificates.empty(); if(populated) ++g_discarded_populated_candidates; o.status=s; o.bodies.clear(); o.impulses.clear(); o.island_certificates.clear(); o.island_count=0; o.contacts_validated=0; o.optimality_certified=false; if(o.bodies.empty()&&o.impulses.empty()&&o.island_certificates.empty()) ++g_rejections_with_empty_physical_arrays; else ++g_rejections_retaining_physical_arrays; o.detail=d; }

ValidationFailure validate_final_state(const Input&source,const Result&published,std::string&reason) {
    const auto c=B::canonical_input(to_baseline(source)); std::map<std::uint64_t,B::Body> before;
    for(const auto&b:c.bodies) if(!before.emplace(b.id,b).second) { reason="duplicate canonical input body"; return ValidationFailure::Structural; }
    std::map<std::uint64_t,const Body*> after;
    for(const auto&b:published.bodies) { if(!finite_body(b)) { reason="nonfinite output body"; return ValidationFailure::Structural; } if(!after.emplace(b.id,&b).second) { reason="duplicate output body"; return ValidationFailure::Structural; } if(!before.contains(b.id)) { reason="unexpected output body"; return ValidationFailure::Structural; } }
    if(after.size()!=before.size()) { reason="missing output body"; return ValidationFailure::Structural; }
    for(const auto&[id,b]:before) { const auto it=after.find(id); if(it==after.end()) { reason="missing output body"; return ValidationFailure::Structural; } const Body&out=*it->second; if(out.kind!=static_cast<std::uint8_t>(b.kind)||!same_bits(out.mass,b.mass)||out.active!=b.active) { reason="body metadata changed"; return ValidationFailure::Preservation; } }
    if(published.impulses.size()!=c.contacts.size()) { reason="canonical impulse cardinality mismatch"; return ValidationFailure::Structural; }
    std::set<std::uint64_t> responding;
    for(std::size_t index=0;index<c.contacts.size();++index) { const auto&ct=c.contacts[index]; const auto a=before.find(ct.a),b=before.find(ct.b); if(a==before.end()||b==before.end()) { reason="contact references unknown body"; return ValidationFailure::Structural; } const bool eligible=a->second.active&&b->second.active&&(a->second.kind==B::BodyKind::Dynamic||b->second.kind==B::BodyKind::Dynamic); const double lambda=published.impulses[index]; if(!std::isfinite(lambda)) { reason="nonfinite canonical impulse"; return ValidationFailure::Structural; } if(!eligible&&lambda!=0.0) { reason="nonzero ineligible canonical impulse"; return ValidationFailure::Structural; } if(eligible) { if(a->second.kind==B::BodyKind::Dynamic) responding.insert(a->first); if(b->second.kind==B::BodyKind::Dynamic) responding.insert(b->first); } }
    for(const auto&[id,b]:before) if(!responding.contains(id)) { const auto it=after.find(id); if(it==after.end()) { reason="missing output body"; return ValidationFailure::Structural; } const Body&out=*it->second; if(!same_bits(out.velocity.x,b.velocity.x)||!same_bits(out.velocity.y,b.velocity.y)||!same_bits(out.velocity.z,b.velocity.z)) { reason="nonresponding stored velocity changed"; return ValidationFailure::Preservation; } }
    return ValidationFailure::None;
}

struct Certificate { bool valid=false; bool accepted=false; Rational energy{},scale{}; };
Certificate certify(const Input&source,const Result&published) {
    Certificate q; const auto cinput=B::canonical_input(to_baseline(source)); std::map<std::uint64_t,B::Body> before; std::map<std::uint64_t,Body> after;
    for(const auto&b:cinput.bodies) before[b.id]=b; for(const auto&b:published.bodies) after[b.id]=b;
    std::map<std::uint64_t,std::array<Dyadic,3>> transfer; for(const auto&b:cinput.bodies) if(b.kind==B::BodyKind::Dynamic&&b.active) transfer[b.id]={Dyadic{},Dyadic{},Dyadic{}};
    Rational e=from_dy(Dyadic{}),s=e;
    for(std::size_t i=0;i<cinput.contacts.size();++i) { const auto&ct=cinput.contacts[i]; const auto ia=before.find(ct.a),ib=before.find(ct.b); if(ia==before.end()||ib==before.end()||i>=published.impulses.size()) return q; const bool eligible=ia->second.active&&ib->second.active&&(ia->second.kind==B::BodyKind::Dynamic||ib->second.kind==B::BodyKind::Dynamic); const auto lambda=exact_binary(published.impulses[i]); if(!lambda.valid) return q; if(!eligible) { if(!zero(lambda)) return q; continue; } if(negative(lambda)) {q.valid=true; return q;} const auto oa=after.find(ct.a),ob=after.find(ct.b); if(oa==after.end()||ob==after.end()) return q; const auto eb=[](const B::Body&b){return b.kind==B::BodyKind::Static?Vec3{}:Vec3{b.velocity.x,b.velocity.y,b.velocity.z};}; const auto ea=[](const Body&b){return b.kind==1?Vec3{}:b.velocity;}; const auto b0=eb(ib->second),a0=eb(ia->second),b1=ea(ob->second),a1=ea(oa->second); const auto nx=exact_binary(ct.normal.x),ny=exact_binary(ct.normal.y),nz=exact_binary(ct.normal.z); if(!nx.valid||!ny.valid||!nz.valid) return q; const auto wm=add(add(mul(nx,sub(exact_binary(b0.x),exact_binary(a0.x))),mul(ny,sub(exact_binary(b0.y),exact_binary(a0.y)))),mul(nz,sub(exact_binary(b0.z),exact_binary(a0.z)))); const auto wp=add(add(mul(nx,sub(exact_binary(b1.x),exact_binary(a1.x))),mul(ny,sub(exact_binary(b1.y),exact_binary(a1.y)))),mul(nz,sub(exact_binary(b1.z),exact_binary(a1.z)))); if(!wm.valid||!wp.valid) return q; const auto wp_abs=abs_rat(from_dy(wp)); const auto wm_abs=abs_rat(from_dy(wm)); const auto scale=compare_status(wp_abs,wm_abs)==ExactComparisonStatus::Greater?wp_abs:wm_abs; const auto primal=compare_status(wp_abs,shift(scale,-42)); if(negative(wp)){if(primal==ExactComparisonStatus::Unsupported) return q;if(primal==ExactComparisonStatus::Greater){q.valid=true;return q;}} if(primal==ExactComparisonStatus::Unsupported) return q; if(!zero(lambda)&&primal==ExactComparisonStatus::Greater){q.valid=true;return q;} e=add_rat(e,abs_rat(from_dy(mul(lambda,wp)))); s=add_rat(s,abs_rat(from_dy(mul(lambda,wm)))); auto add_t=[&](std::uint64_t id,const Dyadic&x,const Dyadic&y,const Dyadic&z){auto it=transfer.find(id); if(it==transfer.end()) return true; auto&v=it->second; v[0]=add(v[0],x);v[1]=add(v[1],y);v[2]=add(v[2],z);return v[0].valid&&v[1].valid&&v[2].valid;}; if(!add_t(ct.a,mul(lambda,neg(nx)),mul(lambda,neg(ny)),mul(lambda,neg(nz)))||!add_t(ct.b,mul(lambda,nx),mul(lambda,ny),mul(lambda,nz))) return q; }
    for(const auto&body:cinput.bodies) if(body.kind==B::BodyKind::Dynamic&&body.active) { const auto&m=exact_binary(body.mass); const auto pit=after.find(body.id); if(!m.valid||m.n.zero()||pit==after.end()) return q; const auto dx=sub(exact_binary(pit->second.velocity.x),exact_binary(body.velocity.x)),dy=sub(exact_binary(pit->second.velocity.y),exact_binary(body.velocity.y)),dz=sub(exact_binary(pit->second.velocity.z),exact_binary(body.velocity.z)); const auto&tv=transfer[body.id]; const auto rx=sub(mul(m,dx),tv[0]),ry=sub(mul(m,dy),tv[1]),rz=sub(mul(m,dz),tv[2]); if(!rx.valid||!ry.valid||!rz.valid)return q; const auto rs=add(add(mul(rx,rx),mul(ry,ry)),mul(rz,rz)),ts=add(add(mul(tv[0],tv[0]),mul(tv[1],tv[1])),mul(tv[2],tv[2])); e=add_rat(e,half(divide_dyadic(rs,m)));s=add_rat(s,half(divide_dyadic(ts,m)));if(!e.valid||!s.valid)return q; }
    q.valid=e.valid&&s.valid;q.energy=e;q.scale=s;if(!q.valid)return q;const auto threshold=shift(s,-42);const auto cmp=compare_status(e,threshold);q.accepted=zero(s)?zero(e):(cmp==ExactComparisonStatus::Less||cmp==ExactComparisonStatus::Equal);return q;
}

struct IslandSlice { Input input; std::vector<std::size_t> indices; };
std::vector<IslandSlice> make_islands(const Input&source) { const auto c=B::canonical_input(to_baseline(source));std::map<std::uint64_t,B::Body>bodies;std::map<std::uint64_t,std::uint64_t>parent;for(const auto&b:c.bodies){bodies[b.id]=b;if(b.kind==B::BodyKind::Dynamic&&b.active)parent[b.id]=b.id;}auto find=[&](auto&&self,std::uint64_t id)->std::uint64_t{auto&p=parent[id];return p==id?id:p=self(self,p);};for(const auto&ct:c.contacts){const auto&a=bodies.at(ct.a),&b=bodies.at(ct.b);if(a.kind==B::BodyKind::Dynamic&&a.active&&b.kind==B::BodyKind::Dynamic&&b.active){auto ra=find(find,a.id),rb=find(find,b.id);if(ra!=rb)parent[ra]=rb;}}std::map<std::uint64_t,std::vector<std::size_t>>groups;for(std::size_t i=0;i<c.contacts.size();++i){const auto&ct=c.contacts[i];const auto&a=bodies.at(ct.a),&b=bodies.at(ct.b);if(!a.active||!b.active)continue;std::uint64_t dyn=0;if(a.kind==B::BodyKind::Dynamic)dyn=a.id;if(b.kind==B::BodyKind::Dynamic)dyn=dyn?dyn:b.id;if(dyn)groups[find(find,dyn)].push_back(i);}std::vector<IslandSlice>out;for(const auto&[root,indices]:groups){IslandSlice s;std::set<std::uint64_t>ids;for(const auto&[id,unused]:parent)if(find(find,id)==root)ids.insert(id);for(const auto i:indices){ids.insert(c.contacts[i].a);ids.insert(c.contacts[i].b);s.indices.push_back(i);s.input.contacts.push_back({c.contacts[i].a,c.contacts[i].b,{c.contacts[i].normal.x,c.contacts[i].normal.y,c.contacts[i].normal.z}});}for(const auto&b:c.bodies)if(ids.count(b.id))s.input.bodies.push_back({b.id,static_cast<std::uint8_t>(b.kind),b.mass,{b.velocity.x,b.velocity.y,b.velocity.z},b.active});out.push_back(std::move(s));}return out; }
struct IslandCertification { bool valid=false,accepted=false; std::vector<Certificate>values;std::size_t attempts=0,accepted_count=0,rejected_count=0,unsupported_count=0,failed_index=0; };
IslandCertification certify_islands(const Input&source,const Result&published){IslandCertification out;const auto islands=make_islands(source);if(islands.empty()){++g_zero_interaction_checks;Certificate q=certify(source,published);out.attempts=1;out.values.push_back(q);out.valid=q.valid;out.accepted=q.valid&&q.accepted;out.accepted_count=out.accepted?1:0;out.rejected_count=out.valid&&!out.accepted?1:0;out.unsupported_count=!out.valid?1:0;return out;}for(std::size_t k=0;k<islands.size();++k){const auto&island=islands[k];Result local=published;local.bodies.clear();local.impulses.clear();for(const auto&b:published.bodies){bool keep=false;for(const auto&ib:island.input.bodies)keep|=b.id==ib.id;if(keep)local.bodies.push_back(b);}for(const auto i:island.indices)local.impulses.push_back(i<published.impulses.size()?published.impulses[i]:0.0);local.status=published.status;const auto q=certify(island.input,local);++out.attempts;out.values.push_back(q);if(!q.valid){++out.unsupported_count;out.failed_index=k;return out;}if(!q.accepted){++out.rejected_count;out.failed_index=k;return out;}++out.accepted_count;}out.valid=true;out.accepted=true;return out;}

Result from_baseline(const B::Result&in,const Input&source){const auto output_start=ProfileClock::now();Result o;o.status=static_cast<Status>(in.status);o.island_count=in.island_count;o.contacts_validated=in.validated_contacts;o.feasibility_residual=in.maximum_feasibility_residual;o.complementarity_residual=in.maximum_complementarity_residual;o.detail=in.detail;o.impulses=in.impulses;for(const auto&b:in.bodies)o.bodies.push_back({b.id,static_cast<std::uint8_t>(b.kind),b.mass,{b.velocity.x,b.velocity.y,b.velocity.z},b.active});g_profile_output_assembly_ns+=profile_elapsed(output_start);if(o.status!=Status::SupportedSolution&&o.status!=Status::NoResponseRequired){note_failure(ValidationFailure::None);reject(o,o.status,o.detail);return o;}std::string reason;++g_final_structural_checks;const auto structural_start=ProfileClock::now();const auto failure=validate_final_state(source,o,reason);g_profile_structural_validation_ns+=profile_elapsed(structural_start);if(failure!=ValidationFailure::None){note_failure(failure);reject(o,Status::UnsupportedNumericalRange,"final publication validation rejected: "+reason);return o;}++g_shared_validator_invocations;const auto shared_start=ProfileClock::now();const bool shared_ok=B::validate_assembled_response_shared(to_baseline(source),in,reason);g_profile_shared_physical_validation_ns+=profile_elapsed(shared_start);if(!shared_ok){++g_shared_validator_rejects;++g_certificate_rejected;note_failure(ValidationFailure::None);reject(o,Status::UnsupportedNumericalRange,"shared physical validator rejected: "+reason);return o;}++g_shared_validator_accepts;if(o.status==Status::NoResponseRequired)++g_final_no_response_checks;else{++g_final_component_momentum_checks;++g_final_energy_checks;}++g_final_optimality_checks;const auto optimality_start=ProfileClock::now();const auto qs=certify_islands(source,o);g_profile_optimality_certification_ns+=profile_elapsed(optimality_start);g_certificate_attempts+=qs.attempts;g_certificate_accepted+=qs.accepted_count;g_certificate_rejected+=qs.rejected_count;g_certificate_unsupported+=qs.unsupported_count;if(!qs.valid||!qs.accepted){note_failure(ValidationFailure::None);reject(o,Status::UnsupportedNumericalRange,"mandatory per-island exact runtime certificate rejected; island="+std::to_string(qs.failed_index));return o;}const auto diagnostic_start=ProfileClock::now();Rational max_norm{};bool have_norm=false;for(const auto&q:qs.values){Result::IslandDiagnostic d;const auto ea=approximate(q.energy),sa=approximate(q.scale);d.energy=ea.value;d.scale=sa.value;d.energy_disposition=ea.disposition;d.scale_disposition=sa.disposition;d.representable=(ea.disposition==Result::DiagnosticDisposition::ExactZero||ea.disposition==Result::DiagnosticDisposition::FiniteRounded)&&(sa.disposition==Result::DiagnosticDisposition::ExactZero||sa.disposition==Result::DiagnosticDisposition::FiniteRounded);Rational ratio;if(zero(q.scale))ratio=zero(q.energy)?from_dy(Dyadic{}):bad_rat();else ratio=divide_rat(q.energy,q.scale);const auto na=approximate(ratio);d.normalized=na.value;d.normalized_disposition=na.disposition;if(na.disposition!=Result::DiagnosticDisposition::ExactZero&&na.disposition!=Result::DiagnosticDisposition::FiniteRounded)d.representable=false;if(ratio.valid&&(!have_norm||compare_status(ratio,max_norm)==ExactComparisonStatus::Greater)){max_norm=ratio;have_norm=true;}o.island_certificates.push_back(d);o.certificate_energy_residual+=d.energy;o.certificate_interaction_scale+=d.scale;}if(have_norm){const auto na=approximate(max_norm);o.normalized_certificate_residual=na.value;o.normalized_disposition=na.disposition;}g_profile_diagnostic_conversion_ns+=profile_elapsed(diagnostic_start);o.optimality_residual=o.certificate_energy_residual;o.optimality_certified=true;return o;}
}

const char*status_name(Status s){switch(s){case Status::SupportedSolution:return"SupportedSolution";case Status::NoResponseRequired:return"NoResponseRequired";case Status::InvalidInput:return"InvalidInput";case Status::UnsupportedNumericalRange:return"UnsupportedNumericalRange";case Status::SingularOrRedundantUnsupported:return"SingularOrRedundantUnsupported";case Status::InfeasibleConstraints:return"InfeasibleConstraints";case Status::WorkloadLimitExceeded:return"WorkloadLimitExceeded";case Status::NonConverged:return"NonConverged";}return"Unknown";}
ExactComparison compare_binary_products(double a,double b,double c,double d){const auto aa=exact_binary(a),bb=exact_binary(b),cc=exact_binary(c),dd=exact_binary(d);if(!aa.valid||!bb.valid||!cc.valid||!dd.valid)return{ExactComparisonStatus::Unsupported,false};const auto l=from_dy(mul(aa,bb)),r=from_dy(mul(cc,dd));const auto s=compare_status(l,r);return{s,s!=ExactComparisonStatus::Unsupported};}
ExactComparison compare_fraction_products(std::int64_t an,std::int64_t ad,std::int64_t bn,std::int64_t bd){if(ad==0||bd==0)return{ExactComparisonStatus::Unsupported,false};auto make=[](std::int64_t v){Z z;const bool n=v<0;const std::uint64_t u=n?static_cast<std::uint64_t>(-(v+1))+1:static_cast<std::uint64_t>(v);z.limb[0]=u;z.negative=n&&u!=0;return z;};Rational a,b;a.n=make(an);a.d=make(ad);b.n=make(bn);b.d=make(bd);const auto s=compare_status(a,b);return{s,s!=ExactComparisonStatus::Unsupported};}
ExactComparison compare_hex_products(const std::string&a,const std::string&b,const std::string&c,const std::string&d){const auto aa=Z::parse_hex(a),bb=Z::parse_hex(b),cc=Z::parse_hex(c),dd=Z::parse_hex(d);if(!aa.valid||!bb.valid||!cc.valid||!dd.valid)return{ExactComparisonStatus::Unsupported,false};const auto l=Z::multiply(aa,bb),r=Z::multiply(cc,dd);if(!l.valid||!r.valid)return{ExactComparisonStatus::Unsupported,false};const int cmp=l.compare(r);return{cmp==0?ExactComparisonStatus::Equal:(cmp<0?ExactComparisonStatus::Less:ExactComparisonStatus::Greater),true};}
Result solve_direct(const Input&i){++g_public_calls;const auto prep=ProfileClock::now();const auto baseline_input=to_baseline(i);g_profile_input_preparation_ns+=profile_elapsed(prep);const auto candidate=ProfileClock::now();const auto baseline_result=B::solve_direct(baseline_input);g_profile_candidate_generation_ns+=profile_elapsed(candidate);auto r=from_baseline(baseline_result,i);if(r.status==Status::SupportedSolution||r.status==Status::NoResponseRequired){++g_published;++g_accepted_public_calls;}else ++g_rejected_public_calls;return r;}
Result solve_projected(const Input&i,std::uint32_t n){++g_public_calls;const auto prep=ProfileClock::now();const auto baseline_input=to_baseline(i);g_profile_input_preparation_ns+=profile_elapsed(prep);const auto candidate=ProfileClock::now();const auto baseline_result=B::solve_projected(baseline_input,n);g_profile_candidate_generation_ns+=profile_elapsed(candidate);auto r=from_baseline(baseline_result,i);if(r.status==Status::SupportedSolution||r.status==Status::NoResponseRequired){++g_published;++g_accepted_public_calls;}else ++g_rejected_public_calls;return r;}
bool valid_input(const Input&i,std::string&r){return B::valid_input(to_baseline(i),r);}Input canonicalize(const Input&i){const auto b=B::canonical_input(to_baseline(i));Input o;for(const auto&x:b.bodies)o.bodies.push_back({x.id,static_cast<std::uint8_t>(x.kind),x.mass,{x.velocity.x,x.velocity.y,x.velocity.z},x.active});for(const auto&x:b.contacts)o.contacts.push_back({x.a,x.b,{x.normal.x,x.normal.y,x.normal.z}});return o;}
}

namespace genesis::multicontact { void reset_certification_counters(){g_certificate_attempts=0;g_certificate_accepted=0;g_certificate_rejected=0;g_certificate_unsupported=0;g_public_calls=0;g_published=0;g_accepted_public_calls=0;g_rejected_public_calls=0;g_zero_interaction_checks=0;g_structural_failures=0;g_preservation_failures=0;g_injected_failures=0;g_natural_failures=0;g_partial_rejections=0;g_shared_validator_invocations=0;g_shared_validator_accepts=0;g_shared_validator_rejects=0;g_final_structural_checks=0;g_final_component_momentum_checks=0;g_final_energy_checks=0;g_final_no_response_checks=0;g_final_optimality_checks=0;g_discarded_populated_candidates=0;g_rejected_responses_checked=0;g_rejections_with_empty_physical_arrays=0;g_rejections_retaining_physical_arrays=0;} CertificationCounters certification_counters(){return {g_certificate_attempts.load(),g_certificate_accepted.load(),g_certificate_rejected.load(),g_certificate_unsupported.load(),g_public_calls.load(),g_published.load(),g_accepted_public_calls.load(),g_rejected_public_calls.load(),g_zero_interaction_checks.load(),g_structural_failures.load(),g_preservation_failures.load(),g_injected_failures.load(),g_natural_failures.load(),g_partial_rejections.load(),g_shared_validator_invocations.load(),g_shared_validator_accepts.load(),g_shared_validator_rejects.load(),g_final_structural_checks.load(),g_final_component_momentum_checks.load(),g_final_energy_checks.load(),g_final_no_response_checks.load(),g_final_optimality_checks.load(),g_discarded_populated_candidates.load(),g_rejected_responses_checked.load(),g_rejections_with_empty_physical_arrays.load(),g_rejections_retaining_physical_arrays.load()};} }

namespace genesis::multicontact { void reset_profile_counters(){g_profile_input_preparation_ns=0;g_profile_candidate_generation_ns=0;g_profile_output_assembly_ns=0;g_profile_structural_validation_ns=0;g_profile_shared_physical_validation_ns=0;g_profile_optimality_certification_ns=0;g_profile_diagnostic_conversion_ns=0;} ProfileCounters profile_counters(){return {g_profile_input_preparation_ns.load(),g_profile_candidate_generation_ns.load(),g_profile_output_assembly_ns.load(),g_profile_structural_validation_ns.load(),g_profile_shared_physical_validation_ns.load(),g_profile_optimality_certification_ns.load(),g_profile_diagnostic_conversion_ns.load()};} }

namespace genesis::multicontact::test_support { namespace { Result injected(::genesis::frozen3b::Result&candidate,const Input&source){const bool old=g_injected_publication;g_injected_publication=true;auto r=::genesis::multicontact::from_baseline(candidate,source);g_injected_publication=old;return r;} } Result publish_corrupted_direct_candidate_for_body(const Input&source,std::uint64_t body_id,double x){auto candidate=::genesis::frozen3b::solve_direct(to_baseline(source));for(auto&b:candidate.bodies)if(b.id==body_id)b.velocity.x=x;return injected(candidate,source);} Result publish_corrupted_direct_candidate(const Input&source,double x){return publish_corrupted_direct_candidate_for_body(source,source.bodies.empty()?0:source.bodies.front().id,x);} Result publish_zero_impulse_approaching_direct_candidate(const Input&source){auto candidate=::genesis::frozen3b::solve_direct(to_baseline(source));const auto canonical=::genesis::frozen3b::canonical_input(to_baseline(source));candidate.status=::genesis::frozen3b::Status::NoResponseRequired;candidate.bodies=canonical.bodies;candidate.impulses.assign(canonical.contacts.size(),0.0);return injected(candidate,source);} Result publish_zero_impulse_approaching_projected_candidate(const Input&source){auto candidate=::genesis::frozen3b::solve_projected(to_baseline(source),1024);const auto canonical=::genesis::frozen3b::canonical_input(to_baseline(source));candidate.status=::genesis::frozen3b::Status::NoResponseRequired;candidate.bodies=canonical.bodies;candidate.impulses.assign(canonical.contacts.size(),0.0);return injected(candidate,source);} Result publish_corrupted_candidate(const Input&source,CorruptionKind kind){auto candidate=::genesis::frozen3b::solve_direct(to_baseline(source));auto body=[&](std::uint64_t id)->::genesis::frozen3b::Body*{for(auto&b:candidate.bodies)if(b.id==id)return&b;return nullptr;};const auto pick=[&](std::uint8_t k,bool active){for(const auto&b:source.bodies)if(b.kind==k&&b.active==active)return b.id;return source.bodies.empty()?0:source.bodies.front().id;};const auto pick_unconnected=[&](){for(const auto&b:source.bodies)if(b.kind==0&&b.active){bool linked=false;for(const auto&ct:source.contacts)if((ct.a==b.id||ct.b==b.id)){const auto other=ct.a==b.id?ct.b:ct.a;const auto it=std::find_if(source.bodies.begin(),source.bodies.end(),[&](const Body&x){return x.id==other;});if(it!=source.bodies.end()&&it->active)linked=true;}if(!linked)return b.id;}return pick(0,true);};const auto pick_later=[&](){std::uint64_t id=pick(0,true);for(const auto&b:source.bodies)if(b.kind==0&&b.active)for(const auto&ct:source.contacts)if(ct.a==b.id||ct.b==b.id)id=std::max(id,b.id);return id;};switch(kind){case CorruptionKind::UnconnectedDynamicVelocity:if(auto*b=body(pick_unconnected()))b->velocity.x+=0.25;break;case CorruptionKind::InactiveDynamicVelocity:if(auto*b=body(pick(0,false)))b->velocity.x+=0.25;break;case CorruptionKind::StaticStoredVelocity:if(auto*b=body(pick(1,true)))b->velocity.x+=0.25;break;case CorruptionKind::KinematicVelocity:if(auto*b=body(pick(2,true)))b->velocity.x+=0.25;break;case CorruptionKind::Mass:if(auto*b=body(pick(0,true)))b->mass+=1.0;break;case CorruptionKind::Classification:if(auto*b=body(pick(0,true)))b->kind=B::BodyKind::Kinematic;break;case CorruptionKind::ActiveState:if(auto*b=body(pick(0,true)))b->active=false;break;case CorruptionKind::MissingBody:if(!candidate.bodies.empty())candidate.bodies.pop_back();break;case CorruptionKind::UnexpectedBody:candidate.bodies.push_back({999999,B::BodyKind::Dynamic,1.0,{0,0,0},true});break;case CorruptionKind::DuplicateBody:if(!candidate.bodies.empty())candidate.bodies.push_back(candidate.bodies.front());break;case CorruptionKind::MissingImpulse:if(!candidate.impulses.empty())candidate.impulses.pop_back();break;case CorruptionKind::UnexpectedImpulse:candidate.impulses.push_back(1.0);break;case CorruptionKind::NonzeroIneligibleImpulse:for(std::size_t i=0;i<source.contacts.size()&&i<candidate.impulses.size();++i){const auto a=std::find_if(source.bodies.begin(),source.bodies.end(),[&](const Body&b){return b.id==source.contacts[i].a;}),b=std::find_if(source.bodies.begin(),source.bodies.end(),[&](const Body&x){return x.id==source.contacts[i].b;});if(a!=source.bodies.end()&&b!=source.bodies.end()&&(!(a->active&&b->active&&(a->kind==0||b->kind==0)))){candidate.impulses[i]=1.0;break;}}break;case CorruptionKind::IncorrectImpulseOwnership:if(candidate.impulses.size()>1)std::swap(candidate.impulses[0],candidate.impulses[1]);break;case CorruptionKind::LaterIsland:if(auto*b=body(pick_later()))b->velocity.x+=0.25;break;case CorruptionKind::ArithmeticUnsupported:if(auto*b=body(pick(0,true)))b->velocity.x=std::numeric_limits<double>::quiet_NaN();break;}return injected(candidate,source);} bool island_certificate_accepts(double energy,double scale){const auto e=from_dy(exact_binary(energy)),s=from_dy(exact_binary(scale));if(!e.valid||!s.valid)return false;if(zero(s))return zero(e);const auto cmp=compare_status(e,shift(s,-42));return cmp==ExactComparisonStatus::Less||cmp==ExactComparisonStatus::Equal;} double nonnegative_contact_sum(const std::vector<double>&contributions){double total=0.0;for(const auto v:contributions){if(!std::isfinite(v))return std::numeric_limits<double>::quiet_NaN();total+=std::abs(v);}return total;} DiagnosticProbe diagnostic_probe(std::int32_t binary_exponent){Rational r;r.n=word(1);r.d=word(1);r.e=binary_exponent;const auto a=approximate(r);return {a.value,a.disposition};} }

namespace genesis::multicontact::test_support {
namespace {
Result b1_008_candidate(const Input& source, bool projected) {
    auto candidate = projected ? ::genesis::frozen3b::solve_projected(to_baseline(source), 1024)
                               : ::genesis::frozen3b::solve_direct(to_baseline(source));
    for (auto& body : candidate.bodies) {
        if (body.kind == ::genesis::frozen3b::BodyKind::Dynamic && body.active) {
            body.velocity.y = std::ldexp(1.0, -22);
            break;
        }
    }
    return injected(candidate, source);
}
Result b1_009_candidate(const Input& source, bool projected) {
    auto candidate = projected ? ::genesis::frozen3b::solve_projected(to_baseline(source), 1024)
                               : ::genesis::frozen3b::solve_direct(to_baseline(source));
    candidate.status = ::genesis::frozen3b::Status::NoResponseRequired;
    return injected(candidate, source);
}
}
Result publish_b1_008_direct_candidate(const Input& source) { return b1_008_candidate(source, false); }
Result publish_b1_008_projected_candidate(const Input& source) { return b1_008_candidate(source, true); }
Result publish_b1_009_direct_candidate(const Input& source) { return b1_009_candidate(source, false); }
Result publish_b1_009_projected_candidate(const Input& source) { return b1_009_candidate(source, true); }
}
