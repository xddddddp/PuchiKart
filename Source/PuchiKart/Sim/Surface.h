#pragma once
#include <cmath>
#include <vector>
#include "SurfaceData.h"
#include "KalimariRail.h"

namespace pk {

// Metres. The render path adds 12 cm to every logical height, including restored decks.
struct SurfaceHit {
    bool solid = false, ramp = false, wall = false, custom = false;
    double z = 0, gx = 0, gy = 0, grip = 1, drag = 0;
    int kind = 0; // 0 void, 1 road, 2 shoulder, 3 timber, 4 gravel, 5 grass
};

struct SurfacePatch {
    double x[3], y[3], z[3];
    int kind;
};

class SurfaceMap {
    using Map = terrain::Map;
    const terrain::Course* course_ = nullptr;
    Map id_ = Map::Unknown;
    std::vector<SurfacePatch> patches_;

    static bool Between(double s, double a, double b) { return a <= s && s < b; }
    bool HasBranch(double s) const {
        switch (id_) {
        case Map::Misty: return Between(s, 888, 1106);
        case Map::Galaxy: return Between(s, 766, 934);
        case Map::Chavoltepec: return Between(s, 964, 1148);
        case Map::Rocky: return Between(s, 5370, 5540);
        case Map::Banshee: return !Road(s);
        default: return false;
        }
    }
    static void Material(SurfaceHit& out, int kind) {
        out.kind = kind;
        out.solid = kind != 0;
        switch (kind) {
        case 2: out.grip = .91; out.drag = .9; break;
        case 3: out.grip = .95; out.drag = .18; break;
        case 4: out.grip = .86; out.drag = 5.1; break;
        case 5: out.grip = .83; out.drag = 6.6; break;
        default: break;
        }
    }
    bool Triangle(double x, double y, SurfaceHit& out) const {
        for (int i=0; i < course_->faceCount; ++i) {
            const terrain::Face& tri = course_->faces[i];
            const double* t = tri.xyz;
            const double ax=t[3]-t[0], ay=t[4]-t[1], az=t[5]-t[2];
            const double bx=t[6]-t[0], by=t[7]-t[1], bz=t[8]-t[2];
            const double det = ax*by - ay*bx;
            if (std::abs(det) < .000001) continue;
            const double u = ((x-t[0])*by - (y-t[1])*bx)/det;
            if (u < -1e-6 || u > 1.000001) continue;
            const double v = (ax*(y-t[1]) - ay*(x-t[0]))/det;
            if (v < -1e-6 || u+v > 1.000001) continue;
            out.z = t[2] + u*az + v*bz;
            out.gx = (az*by - bz*ay)/det;
            out.gy = (bz*ax - az*bx)/det;
            out.custom = true;
            out.ramp = tri.lip;
            Material(out, tri.kind);
            return true;
        }
        return false;
    }

public:
    bool Identify(double x, double y, double z) {
        patches_.clear();
        id_ = Map::Unknown;
        course_ = nullptr;
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
        for (const auto& c : terrain::courses) {
            if (std::abs(c.x-x) > .001 || std::abs(c.y-y) > .001 || std::abs(c.z-z) > .001) continue;
            course_ = &c;
            id_ = c.map;
            for (int i=0; i<c.faceCount; ++i) {
                const auto& tri = c.faces[i];
                if (!tri.draw) continue;
                SurfacePatch patch{};
                patch.kind = tri.kind;
                for (int j=0; j<3; ++j) {
                    patch.x[j]=tri.xyz[j*3]; patch.y[j]=tri.xyz[j*3+1]; patch.z[j]=tri.xyz[j*3+2];
                }
                patches_.push_back(patch);
            }
            return true;
        }
        return false;
    }
    bool Active() const { return course_ != nullptr; }
    const std::vector<SurfacePatch>& Patches() const { return patches_; }
    bool Road(double s) const { return id_ != Map::Banshee || !Between(s, 1082, 1148); }
    bool IsKalimari() const { return id_==Map::Kalimari; }
    bool IsLondon() const { return id_==Map::London; }
    bool IsChorros() const { return id_==Map::Chorros; }
    int Fork(double s) const {
        if (id_==Map::Misty && Between(s,842,927)) return -1;
        if (id_==Map::Chavoltepec && Between(s,958,1034)) return 1;
        if (id_==Map::Galaxy && Between(s,738,794)) return 1;
        if (id_==Map::Rocky && Between(s,5414,5455)) return 1;
        return 0;
    }
    bool Rainy() const {
        return id_==Map::Misty || id_==Map::Rocky || id_==Map::Turnpike || id_==Map::Chorros || IsLondon();
    }
    double WaterFilm(double fraction) const {
        if (!Rainy()) return 0.;
        // A covered road still holds some water. Tyres dry gradually in Race.
        for (const auto& roof:terrain::shelters)
            if (id_==roof.map && Between(fraction,roof.begin,roof.end)) return .24;
        return 1.;
    }
    // Signposted drops. Verified with lateral rays and ground samples
    // on the original meshes beyond each painted edge.
    bool Cliff(double s, int side) const {
        switch (id_) {
        case Map::Canyon:
            return side>0 ? Between(s,2104.,2180.) : Between(s,2848.,2924.);
        case Map::Rocky:
            return side>0 ? Between(s,4220.,4256.) : Between(s,5104.,5156.) || Between(s,1004.,1036.);
        case Map::Castle:
            return side>0 ? Between(s,896.,940.) : Between(s,646.,688.);
        case Map::Galaxy: return side<0 && Between(s,480.,512.);
        case Map::Meteoro: return side<0 ? Between(s,628.,696.) : Between(s,528.,560.);
        case Map::Banshee: return side<0 && Between(s,806.,820.);
        case Map::Misty: return side>0 && Between(s,1012.,1040.);
        default: return false;
        }
    }
    // Visual guard rail spans. Other edges, except signposted openings,
    // retain physical containment at the outer limit of measured terrain.
    bool Wall(double s, int side) const {
        if (!Active()) return true;
        if (!(s>=0. && s<course_->length)) return false;
        const int i=static_cast<int>(s*.25);
        return (course_->edges[i].rails & (side<0?1:2))!=0;
    }
    // Signed crossfall around the main axis. Query samples this independently at each
    // wheel. Keep the lane's longitudinal grade and safe checkpoints on banked roads.
    double Raise(double s, double lateral) const {
        if (id_ != Map::Rocky) return 0.;
        for (const auto& bend : terrain::banks) {
            if (!Between(s,bend.start,bend.end)) continue;
            const double t = (s-bend.start)*.25;
            const int k = static_cast<int>(t);
            return lateral*(bend.grade[k] + (t-k)*(bend.grade[k+1]-bend.grade[k]));
        }
        return 0.;
    }
    double Shoulder(double s, int side, double* drop = nullptr) const {
        if (drop) *drop = 0.;
        if (!Active() || !std::isfinite(s) || !Road(s) || s < 0 || s >= course_->length || Wall(s, side)) return 0;
        const int a = static_cast<int>(s * .25);
        const int b = a + 1 == course_->count ? 0 : a + 1;
        const double f = (s - a*4.) / (b == 0 ? course_->length - a*4. : 4.);
        const terrain::Edge first = course_->edges[a], last = course_->edges[b];
        if (drop) {
            const double z0 = side > 0 ? first.rightZ : first.leftZ;
            const double z1 = side > 0 ? last.rightZ : last.leftZ;
            *drop = .01*(z0 + (z1-z0)*f);
        }
        const double lo = side > 0 ? first.right : first.left;
        const double hi = side > 0 ? last.right : last.left;
        return (lo + (hi-lo)*f)*.25;
    }
    // Physical clearance in metres from the guide curve. A zero result
    // is reserved for an open route or a body already below the deck.
    double Obstacle(double s, int side, double halfWidth, double lateral, double dz, bool enter=true) const {
        if (!Active()) return halfWidth;
        if (dz < -1.25 && id_!=Map::Banshee) return 0.;
        // A kart that has already missed a separate deck must recover at
        // its last checkpoint, never get dragged sideways onto the main road.
        if (side*lateral>halfWidth+Shoulder(s,side)+1.5) return 0.;
        if (Wall(s,side)) return halfWidth;
        if (Cliff(s,side)) return 0.;
        if (id_==Map::Chorros) return halfWidth+(side<0?.25:.40);
        if (id_==Map::Rocky && Between(s,2370.,side<0?2524.7:2625.)) return side<0?5.43:5.29;
        const double width=halfWidth+Shoulder(s,side);
        // Enter at the authored openings only. Once committed to a branch,
        // a driver can cross a gap without being snapped to the main lane.
        if (HasBranch(s) && id_!=Map::Banshee && side==(id_==Map::Misty?-1:1)) {
            if (side*lateral>width+.25) return 0.;
            if (!enter) return width;
            if (Fork(s)==side && ((id_==Map::Misty && s>=888.) || (id_==Map::Chavoltepec && s>=995.) ||
                                  (id_==Map::Galaxy && s>=766.) || (id_==Map::Rocky && s>=5443.))) return 0.;
        }
        return width;
    }
    bool Furniture(double s, int side) const { return !HasBranch(s) && Shoulder(s,side) < .5; }
    // A light sits on a short bracket beyond the *outer* driveable edge.
    // A wide shoulder is usable road, not a reason to remove the entire light row.
    bool LampSite(double s, int side, double halfWidth, double& offset, double& height) const {
        // Keep lamp bases off the river spans, and clear of the façades.
        if (IsLondon() && (!(s>=0. && s<course_->length) || Between(s,1085.,1230.) || Between(s,2255.,2396.) ||
            (course_->edges[static_cast<int>(s*.25)].rails & (side<0 ? 4 : 8)))) return false;
        if (IsKalimari()) for(const auto& crossing:rail::Crossings)
            if(std::abs(crossing[0]-s)<19.)return false;
        if (!Active() || id_==Map::Meteoro || (id_==Map::Chorros && side>0)) return false;
        double drop=0.;
        const double width=Shoulder(s,side,&drop);
        for (int step=-4; step<=4; ++step) {
            double along=s+.5*step;
            if (along<0.) along+=course_->length;
            if (along>=course_->length) along-=course_->length;
            if (!Road(along) || HasBranch(along) || std::abs(Shoulder(along,side)-width)>.15)
                return false;
        }
        const double bank=Raise(s,side*halfWidth);
        const double mix=width<1.35?width/1.35:1.;
        height=bank+(drop-bank)*mix*mix*(3.-2.*mix);
        if (IsLondon()) {
            const auto lamp=static_cast<unsigned>(s/33.);
            if(lamp>=sizeof(terrain::londonLamps)/sizeof(double) || terrain::londonLamps[lamp]<-2.) return false;
            height=terrain::londonLamps[lamp];
        }
        offset=side*(halfWidth+width+1.62);
        return true;
    }
    SurfaceHit Query(double x, double y, double z, double s, double lateral,
                     double roadZ, double halfWidth) const {
        SurfaceHit out{};
        if (!std::isfinite(x+y+z+s+lateral+roadZ+halfWidth)) return out;
        out.z = roadZ;
        const int side = lateral > 0 ? 1 : -1;
        const double extra = std::abs(lateral) - halfWidth;
        out.wall = Wall(s, side);
        if (Road(s) && extra <= 0) {
            out.z += Raise(s,lateral);
            Material(out, 1);
            return out;
        }
        if (!Active() || out.wall) return out;
        if (HasBranch(s) && Triangle(x, y, out)) return out;
        double drop = 0.;
        if (Road(s) && extra <= Shoulder(s, side, &drop)) {
            const double outer = Raise(s, side*halfWidth);
            const double blend = extra < 1.35 ? extra/1.35 : 1.;
            out.z += outer + (drop-outer)*blend*blend*(3. - 2.*blend);
            Material(out, id_ == Map::Misty || id_ == Map::Banshee ? 3
                         : id_ == Map::Castle || id_ == Map::Rocky || id_ == Map::Kalimari ? 4 : id_ == Map::Chavoltepec ? 5 : 2);
        }
        return out;
    }
};
} // namespace pk
