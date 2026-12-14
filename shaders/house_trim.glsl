#ifndef FROG_HOUSE_TRIM
#define FROG_HOUSE_TRIM

// These surfaces live in the existing five-box rooftop batch. One ribbon
// wraps a roof edge with an outward pitch, fascia and soffit. Return the
// ends of a detached gable over its raking boards. A party wall stops at
// the neighbour's brickwork. Use the measured corners, not the bounds.
void eave(Building b, uint vertex, uint region, float rise, bool hip, bool pair) {
    uint edge = vertex / 18u;
    bool longSide = edge < 2u;
    uint shortEdge=hip ? edge-2u : (edge-2u)/2u;
    uint base = b.mesh.x;
    vec2 axis = b.axes.xy;
    vec2 first = points[base+1u];
    uint turn = abs(dot(first-points[base],axis)) < abs(dot(points[base+2u]-first,axis)) ? 1u : 0u;
    // Outlines can start on either side. Follow the winding even when
    // the stored frame uses the opposite of the first long edge.
    vec2 along = points[base+turn+1u]-points[base+turn];
    if (dot(along,axis)<0.) axis=-axis;
    uint side = longSide ? edge*2u : 1u+2u*shortEdge;
    vec2 a=points[base+((turn+side)&3u)], c=points[base+((turn+side+1u)&3u)];
    vec2 u = side < 2u ? axis : -axis;
    vec2 v = vec2(-u.y,u.x);
    float extent = region==japanCity ? .48 : region==britishCity ? .157 : pair ? .224 : .318;
    float drop = extent * min(.88, rise/b.axes.w);
    float reach = hip ? extent : pair ? 0. : extent*.72;
    vec3 innerL=vec3(a.x,-rise,a.y),innerR=vec3(c.x,-rise,c.y);
    vec3 outerL, outerR;
    if(longSide) {
        vec2 l=a-reach*u-extent*v, r=c+reach*u-extent*v;
        outerL=vec3(l.x,-rise-drop,l.y);
        outerR=vec3(r.x,-rise-drop,r.y);
    } else if(hip) {
        vec2 l=a+reach*u-extent*v, r=c+reach*u+extent*v;
        outerL=vec3(l.x,-rise-drop,l.y);
        outerR=vec3(r.x,-rise-drop,r.y);
    } else {
        vec3 ridge=vec3(.5*(a.x+c.x),0.,.5*(a.y+c.y));
        vec3 cap=ridge+vec3(u.x,0.,u.y)*reach;
        if ((edge&1u)==0u) {
            vec2 l=a+reach*u-extent*v;
            innerR=ridge;
            outerL=vec3(l.x,-rise-drop,l.y);
            outerR=cap;
        } else {
            vec2 r=c+reach*u+extent*v;
            innerL=ridge;
            outerL=cap;
            outerR=vec3(r.x,-rise-drop,r.y);
        }
    }
    float board=region==japanCity?.185:.142;
    uint face=vertex/6u%3u;
    vec3 down=vec3(0.,board,0.);
    vec3 p=outerL,q=outerR,r=innerL,s=innerR;
    if(face==1u) {
        r=p; s=q; p-=down; q-=down;
    } else if(face==2u) {
        p=innerL-down; q=innerR-down;
        r=outerL-down; s=outerR-down;
    }
    uint which=wallCorners[vertex%6u];
    vec3 pos=which==0u?p:which==1u?q:which==2u?r:s;
    pos.y+=b.center.y;
    normal=normalize(cross(r-p,q-p));
    origin=pos;
    uv=vec3(float(which&1u)*length(q-p),float(which>>1u),board);
    uint kind=face==0u?14u:15u;
    style=uvec3(b.paint,b.seed,describe(14u,uint(b.roof.w),kind|(region<<4)));
}

// The support disc recorded by the decoder keeps every flue inside the
// roof, including concave footprints. A terrace stack is near the same
// party wall on each plot, even when the source rings use opposite axes.
void houseTrim(Building b, uint vertex, uint code, bool depthPass, vec2 shift, float scale) {
    uint region=districtOf(code);
    bool hip=((code>>12u)&63u)!=0u;
    bool pair=region==britishCity||region==italyCity||region==medCity;
    uint skirt=b.mesh.y!=4u ? 0u : hip ? 72u : pair ? 36u : 108u;
    float rise=float(code>>18u)*.125;
    if(vertex<skirt) {
        eave(b,vertex,region,rise,hip,pair);
    } else {
        uint j=vertex-skirt;
        float v=float((b.seed>>17u)&255u)/255.;
        mat2 axes=mat2(b.axes.xy,vec2(-b.axes.y,b.axes.x));
        vec2 p;
        float h;
        uint detail;
        if (region==japanCity) {
            // Bedded ridge rolls with stacked end caps.
            float run=b.axes.z*(1.-float((code>>12u)&63u)/64.);
            if(j>=30u || b.mesh.y!=4u) {
                gl_Position=vec4(0.,0.,-1.,1.);
                return;
            }
            serviceBox(j,14u,vec3(run,.143,.138),-.089,vec2(0.),p,h,normal,detail);
            detail=14u|(region<<4);
            p=axes*p+b.center.xz-b.roof.xy;
        } else {
            float side=dot(b.axes.xy,vec2(.79,.55))<0.?-1.:1.;
            vec2 center=pair?vec2(side*max(.0,min(b.roof.z-.57,b.axes.z*.75)),0.):vec2(.211,-.28)*b.roof.z;
            float a=pair?.288:.246, depth=pair?.606:.286;
            float lip=.68+.71*v;
            uint body=region==britishCity||region==northAmericaCity?10u:1u;
            if (skirt>72u) {
                if(j>=30u) {gl_Position=vec4(0.,0.,-1.,1.); return;}
                serviceBox(j,body,vec3(a,.5*(rise+lip),depth),-rise,center,p,h,normal,detail);
            } else if (j<24u) {
                serviceBox(j,body,vec3(a,.5*(rise+lip),depth),-rise,center,p,h,normal,detail);
            } else if(j<54u) {
                serviceBox(j-24u,2u,vec3(a+.056,.068,depth+.053),lip,center,p,h,normal,detail);
            } else {
                uint pots=pair?(hip?1u:2u):0u;
                if(j>=54u+30u*pots) {gl_Position=vec4(0.,0.,-1.,1.); return;}
                center.y+=pots==1u?0.:j<84u?-.29:.29;
                serviceBox((j-54u)%30u,3u,vec3(.138,.184+.09*v,.138),lip+.136,center,p,h,normal,detail);
            }
            p=axes*p;
        }
        vec2 point=p+b.roof.xy;
        origin=vec3(point.x,b.center.y+h,point.y);
        normal.xz=axes*normal.xz;
        style=uvec3(b.paint,b.seed,describe(14u,code,detail));
    }
    origin.xz=shift+origin.xz*vec2(scale,1.);
    gl_Position=depthPass ? shadowPosition(origin) : projectObject(origin);
}
#endif
