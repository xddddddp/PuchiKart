#pragma once

#include "ProceduralMeshComponent.h"
#include "TrailMotion.h"

namespace pkfx {
// The stage owns all components. Allocate the section and its index buffer
// once, then submit only positions and colours for these unlit quads.
struct Stream {
    TArray<FVector> positions;
    TArray<FColor> colours;

    void Install(UProceduralMeshComponent* mesh, int section, int count) {
        FProcMeshSection geometry;
        geometry.bEnableCollision = false;
        positions.Reserve(count * 4);
        colours.Reserve(count * 4);
        geometry.ProcVertexBuffer.Reserve(count * 4);
        geometry.ProcIndexBuffer.Reserve(count * 6);
        for (int j = 0; j < count; ++j) {
            const int start = geometry.ProcVertexBuffer.Num();
            for (int i = 0; i < 4; ++i) {
                FProcMeshVertex vertex;
                vertex.Position = FVector(i > 1 ? -1. : 1., i == 0 || i == 3 ? -1. : 1., 0.);
                vertex.Normal = FVector::UpVector;
                vertex.Color = FColor(0,0,0,0);
                geometry.SectionLocalBox += vertex.Position;
                geometry.ProcVertexBuffer.Add(vertex);
            }
            for (int i : {0,2,1,0,3,2}) geometry.ProcIndexBuffer.Add(start+i);
        }
        mesh->SetProcMeshSection(section, geometry);
    }
    void Quad(FVector a, FVector b, FVector c, FVector d, FColor tint, uint8 fade) {
        positions.Add(a); positions.Add(b); positions.Add(c); positions.Add(d);
        colours.Add(tint); colours.Add(tint);
        tint.A = fade;
        colours.Add(tint); colours.Add(tint);
    }
    void Upload(UProceduralMeshComponent* mesh, int section) {
        mesh->UpdateMeshSection(section,positions,TArray<FVector>(),TArray<FVector2D>(),colours,TArray<FProcMeshTangent>());
        positions.Reset();
        colours.Reset();
    }
};

struct Sparks {
    Stream hot, glow;
    Charge charge;
    int lastJet = 0;
    double next = 0.;

    void Install(UProceduralMeshComponent* mesh) {
        hot.Install(mesh,0,FlameCount*4);
        glow.Install(mesh,1,FlameCount*2+2);
    }
    void Tick(UProceduralMeshComponent* mesh, double now, int id, bool reduced) {
        if (now < next) return;
        next = now + (reduced ? .050 : .016);
        for (int side : {-1,1}) {
            const double time = now + .21 * id + .09 * side + .10;
            for (const Ember& ember : Embers) {
                const auto flame = SampleFlame(time, ember);
                const FVector a(-flame.along,side*(55.+flame.lateral),flame.height);
                const FVector b = a + FVector(-flame.extent,side*flame.rise,flame.rise);
                const FVector w(0.,flame.width,flame.width);
                const FVector h(0.,-flame.width,flame.width);
                hot.Quad(a-w,a+w,b+w*.06,b-w*.06,FColor::White,255);
                hot.Quad(a-h,a+h,b+h*.06,b-h*.06,FColor::White,255);
                glow.Quad(a-w*3.,a+w*3.,b+w,b-w,FColor(255,255,255,86),0);
            }
            const FVector root(0.,side*54.,.5), tip(-111.,side*68.,.5);
            const FVector wide(0.,10.,0.);
            glow.Quad(root-wide,root+wide,tip+wide*2.,tip-wide*2.,FColor(255,255,255,92),0);
        }
        hot.Upload(mesh,0);
        glow.Upload(mesh,1);
    }
};

struct Wake {
    struct Sample {
        FVector centre = FVector::ZeroVector;
        FVector right = FVector::RightVector;
        FVector up = FVector::UpVector;
        double time = 0.;
    };
    UProceduralMeshComponent* mesh = nullptr;
    Stream spray;
    Sample history[Segments + 1];
    bool hasHistory = false;
    double next = 0.;
    int recovery = -1;

    void Install(UProceduralMeshComponent* component, bool bike) {
        mesh = component;
        spray.Install(mesh,0,(bike ? 1 : 2) * (2 * Segments + DropCount));
        mesh->SetVisibility(false);
        mesh->SetCullDistance(4400.f);
    }
    void Hide() {
        if (mesh && mesh->IsVisible()) mesh->SetVisibility(false);
        hasHistory = false;
        next = 0.;
    }
    void Tick(double now, int id, const FVector& axle, const FRotator& road,
              double amount, double scale, bool bike, bool reduced, int recoveries) {
        if (!mesh || amount <= 0.) { Hide(); return; }
        const auto& latest = history[0];
        // Accept the displacement of a 240 km/h boost even at 15 Hz.
        // A teleport or recovery must never draw a streak across the map.
        const double elapsed = now - latest.time;
        const double limit = 140. + 7000.*elapsed;
        if (recovery != recoveries || elapsed < 0. || elapsed > Lifetime ||
            FVector::DistSquared(axle,latest.centre) > limit*limit) Hide();
        recovery = recoveries;
        // Stay attached to the rear even between updates on distant opponents.
        mesh->SetWorldLocation(axle);
        if (now < next) return;
        next = now + (reduced ? .040 : .008);
        const Sample head{axle, road.RotateVector(FVector::RightVector), road.RotateVector(FVector::UpVector), now};
        if (!hasHistory) {
            for (auto& knot : history) knot = head;
            hasHistory = true;
            return;
        }
        if (now - latest.time >= Spacing - 1.e-6) {
            for (int j = Segments; j > 0; --j) history[j] = history[j-1];
            history[0] = head;
        }
        // Sample in world space so a slide curves the plume behind both tyres.
        const auto at = [&](double age) {
            const double when = now - Lifetime * age;
            const Sample* newer = &head;
            for (const auto& older : history) {
                if (older.time <= when && newer->time > older.time) {
                    const double t = Unit((when - older.time)/(newer->time - older.time));
                    return Sample{FMath::Lerp(older.centre,newer->centre,t),
                                  FMath::Lerp(older.right,newer->right,t),
                                  FMath::Lerp(older.up,newer->up,t),when};
                }
                newer = &older;
            }
            return history[Segments];
        };
        for (int side : {-1,1}) {
            if (bike && side < 0) continue;
            const auto centre = [&](const Sample& s, double u) {
                return s.centre - axle + s.right * (scale * (bike ? 0. : side*(34.+7.*u))) +
                       s.up * (scale * (4. + 23.*u*amount));
            };
            FVector prev[3] = {};
            double previousOpacity = 0.;
            for (int j = 0; j <= Segments; ++j) {
                const double u = double(j) / Segments;
                const Sample knot = at(u);
                const FVector middle = centre(knot,u);
                const double width = scale * (5. + u*24.);
                const FVector edge = knot.right * width + knot.up * (side * width * .55);
                const FVector curr[3] = {middle-edge, middle, middle+edge};
                const double opacity = 52.*amount*(1.-u)*(1.-u);
                if (j != 0) {
                    for (int k : {0,2}) {
                        const FColor water(108,141,173,static_cast<uint8>(.5*(opacity+previousOpacity)));
                        spray.Quad(prev[1],curr[1],curr[k],prev[k],water,0);
                    }
                }
                previousOpacity = opacity;
                for (int k = 0; k < 3; ++k) prev[k]=curr[k];
            }
            for (int j=0; j<DropCount; ++j) {
                const auto drop = SampleDrop(now+.01*(id+1)+.07*(side+1),j);
                const double u = drop.age;
                const Sample knot = at(u);
                const double arc = 4.*u*(1.-u);
                const FVector p = centre(knot,u) + knot.right*(scale * 23.*drop.lateral) +
                                  knot.up*(scale * amount * arc * (13.+12.*drop.lift));
                const double radius = scale * (.65 + 2.25*drop.size);
                const FVector w = knot.right * radius;
                const FVector tip = p + (FVector::CrossProduct(knot.up,knot.right)*3.+knot.up)*radius;
                const uint8 alpha = static_cast<uint8>(135.*amount*(1.-u)*drop.size);
                spray.Quad(p-w,p+w,tip+w*.25,tip-w*.25,FColor(156,190,213,alpha),0);
            }
        }
        spray.Upload(mesh,0);
        if (!mesh->IsVisible()) mesh->SetVisibility(true);
    }
};
} // namespace pkfx
