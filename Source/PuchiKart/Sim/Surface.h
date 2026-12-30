#pragma once
#include <cmath>
#include <vector>
#include "SurfaceData.h"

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
        case Map::Canyon: return Between(s,154,174);
        case Map::Castle: return Between(s,644,664) || Between(s,895,915);
        case Map::Meteoro: return Between(s,489,508);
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
        case 4: out.grip = .74; out.drag = 5.8; break;
        case 5: out.grip = .68; out.drag = 7.4; break;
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
    bool Rainy() const {
        return id_==Map::Misty || id_==Map::Rocky || id_==Map::Turnpike;
    }
    double WaterFilm(double fraction) const {
        if (!Rainy()) return 0.;
        // A covered road still holds some water. Tyres dry gradually in Race.
        for (const auto& roof:terrain::shelters)
            if (id_==roof.map && Between(fraction,roof.begin,roof.end)) return .24;
        return 1.;
    }
    bool Wall(double s, int side) const {
        switch(id_) {
        case Map::Misty: return side > 0 ? Between(s,1330,1360) : Between(s,358,378);
        case Map::Banshee: return side > 0 ? Between(s,120,150) : Between(s,312,342);
        case Map::Chavoltepec: return side > 0 ? Between(s,462,482) : Between(s,743,765);
        case Map::Castle: return side > 0 ? Between(s,2010,2034) : Between(s,1480,1502);
        case Map::Galaxy: return side > 0 && (Between(s,274,296) || Between(s,736,758));
        case Map::Rocky: return side > 0 ? Between(s,1716,1768) || Between(s,4574,4618)
                                       : Between(s,1678,1718) || Between(s,4566,4598);
        case Map::Canyon: return false; // Both edges open, including the two old guards.
        case Map::Meteoro: return side > 0 ? Between(s,158,188) : Between(s,1092,1124);
        case Map::Turnpike: return side > 0 ? Between(s,272,316) : Between(s,1521,1545);
        default: return true;
        }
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
    // Solid mesh sections, in route metres. The rock foot (PKM section 2)
    // follows the *outside* of the drivable shoulder. Never contain the
    // opposite cliff. Leave flying/falling karts beyond the face alone.
    double Obstacle(double s, int side, double halfWidth, double lateral, double dz) const {
        if (Wall(s,side)) return halfWidth;
        if (dz < -1.25) return 0.;
        double face=0.;
        if (id_==Map::Canyon && side<0 && dz<5. &&
            (s<125.8 || Between(s,211.2,562.7) || Between(s,678.3,750.7) ||
             Between(s,775.1,925.3) || Between(s,1017.1,1166.9) ||
             Between(s,1217.7,1271.2) || Between(s,1310.4,1456.5) || s>=3159.)) {
            const double width=Shoulder(s,side);
            if (width>=.75) face=halfWidth+width;
        }
        // The covered gallery of Rocky Pass has two vertical walls.
        if (id_==Map::Rocky && Between(s,2370.,side<0?2524.7:2625.) && dz<4.6)
            face=side<0?5.43:5.29;
        return side*lateral>face+.65 ? 0. : face;
    }
    bool Furniture(double s, int side) const { return !HasBranch(s) && Shoulder(s,side) < .5; }
    // A light sits on a short bracket beyond the *outer* driveable edge.
    // A wide shoulder is usable road, not a reason to remove the entire light row.
    bool LampSite(double s, int side, double halfWidth, double& offset, double& height) const {
        if (!Active() || id_==Map::Meteoro) return false;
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
            if ((id_ == Map::Canyon || id_ == Map::Castle || id_ == Map::Meteoro)
                && HasBranch(s) && Triangle(x, y, out)) return out;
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
                         : id_ == Map::Castle ? 4 : id_ == Map::Chavoltepec ? 5 : 2);
        }
        return out;
    }
};
} // namespace pk
