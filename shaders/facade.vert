#version 450
#extension GL_GOOGLE_include_directive : require
#include "district.glsl"
layout(location=0) in vec4 center;
layout(location=1) in vec4 axes;
layout(location=2) in uvec4 part;
layout(location=0) out vec3 origin;
layout(location=1) out vec3 normal;
layout(location=2) out vec2 uv;
layout(location=3) flat out uvec3 style;
layout(location=4) flat out vec2 halfSize;
layout(location=5) out float aboveFloor;
layout(location=6) flat out float paneOffset;
layout(constant_id=0) const bool depthPass=false;
layout(set=0,binding=30,std430) readonly buffer Foundations { uint bits[]; };

// Streamed attachments share the parent's computed foundation and fade.
// Bay buildings have an absolute datum and no page table, even in shadows.
void main(){
    uint index=part.w;
    uint slot=index/cityBuildings;
    bool paged=frame.site.w==4.;
    float height=0.;
    if(paged){
        uint seed=buildings[index+atlas.offsets.x].seed;
        height=uintBitsToFloat(bits[atlas.geometry.x+index]);
        if(height < -1. || atlas.transform[slot].w<=float(seed>>16u)*(1./65536.)){
            gl_Position=vec4(0.,0.,-1.,1.);
            return;
        }
    }
    vec2 t=axes.xy;
    mat3 basis=mat3(vec3(t.x,0.,t.y),vec3(0.,1.,0.),vec3(t.y,0.,-t.x));
    int face=gl_VertexIndex/6;
    const vec2 corners[6]=vec2[](vec2(-1.,-1.),vec2(1.,-1.),vec2(1.,1.),vec2(-1.,-1.),vec2(1.,1.),vec2(-1.,1.));
    uv=corners[gl_VertexIndex%6];
    vec3 size=vec3(axes.z,center.w,axes.w);
    float signum=(face&1)==0?1.:-1.;
    vec3 p,n;
    if(face<2){
        p=vec3(uv.x*signum,uv.y,signum);
        n=vec3(0.,0.,signum);
        halfSize=size.xy;
    }else if(face<4){
        p=vec3(signum,uv.y,-uv.x*signum);
        n=vec3(signum,0.,0.);
        halfSize=size.zy;
    }else{
        p=vec3(uv.x,signum,-uv.y*signum);
        n=vec3(0.,signum,0.);
        halfSize=size.xz;
    }
    p*=size;
    if(part.z==18u){
        p.y-=.40*p.z;
        n.z+=.40*n.y;
    }else if(part.z==40u){
        // Close the ends of a fabric awning with a triangular return.
        if(p.z>0. && p.y>0.) p.y=-size.y;
        if(face==4)n.z=size.y/size.z;
    }else if(part.z==22u){
        float rise=(part.y&0x80000000u)!=0u?1.:-1.;
        p.y+=rise*p.x;
        n.x-=rise*n.y;
    }else if(part.z==35u){
        // The ridgeline is parallel to the extrusion. Collapse the top
        // of the box and rotate each rake normal into the new plane.
        if(p.y>0.)p.x=0.;
        if(face<2)uv.x=p.x/size.x;
        if(face==2 || face==3)n.y=size.x/(2.*size.y);
    }else if(part.z==36u || part.z==38u){
        float descent=float(part.y&65535u)/1024.;
        if(part.z==36u || p.y>0.){
            p.y-=descent*p.x;
            n.x+=descent*n.y;
        }
    }else if(part.z==39u){
        vec2 offset=(vec2(part.y&65535u,part.y>>16)-32768.)*.001;
        if(p.y>0. && p.z>0.)p.y+=p.x<0.?offset.x:offset.y;
        if(face==4){
            bool outer=gl_VertexIndex%6<3;
            n.x=outer?(offset.x-offset.y)/(2.*size.x):0.;
            n.z=-(outer?offset.y:offset.x)/(2.*size.z);
        }
    }else if(part.z==47u){
        float flap=.5-.5*uv.y;
        float amount=sin(47.*float(part.y&3u)+1.47);
        p.z+=flap*(.016+.026*amount+.012*uv.x);
        p.x+=flap*.011*amount;
        p.y+=flap*.008*amount*uv.x;
    }else if(part.z==46u){
        // A lantern has five rings. Let every pair of half cylinders share
        // the same rim positions and a continuous normal across the joint.
        uint segment=(part.y&15u)-1u;
        float along=(float(face)+.5+.5*uv.x)/6.;
        float angle=3.14159265*(along+float(segment&1u)-.5);
        float row=(float(segment>>1u)*2.+uv.y-4.)/5.;
        vec2 axis=vec2(sin(angle),cos(angle));
        float radius=sqrt(1.-.762*row*row);
        p.xz=axis*size.xz*radius;
        p.y=uv.y*size.y;
        n=vec3(axis.x*radius,.676*row,axis.y*radius);
        halfSize=vec2(size.x*1.57,5.*size.y);
        uv=vec2(along*2.-1.,row);
    }else if(part.z==45u || part.z==48u){
        float along=(float(face)+.5+.5*uv.x)/6.;
        float angle=3.14159265*(along+float((part.y-1u)&1u));
        n=vec3(sin(angle),0.,-cos(angle));
        p.xz=n.xz*size.xz;
        p.y=uv.y*size.y;
        if(part.z==48u){
            p.xz*=.64-.36*uv.y;
            n.y=1.01;
        }
        halfSize=size.xy;
    }else if(part.z==43u){
        if(part.y==3u){
            // Twelve triangles sharing the centre of the seat or table.
            int i=gl_VertexIndex/3;
            int corner=gl_VertexIndex%3;
            float angle=float(i+corner)*.523598776;
            uv=corner==2?vec2(0.):vec2(cos(angle),sin(angle));
            p=vec3(uv.x,0.,uv.y)*size;
            n=vec3(0.,1.,0.);
            halfSize=size.xz;
        }else{
            float along=(float(face)+.5+.5*uv.x)/6.;
            bool cane=part.y==4u;
            float angle=cane?mix(-1.54,1.54,along):3.14159265*(along+float(part.y-1u));
            n=vec3(sin(angle),0.,-cos(angle));
            p.xz=n.xz*size.xz;
            p.y=uv.y*size.y;
            if(cane){
                // Bend the seat back and taper its top rail away from
                // the diner, leaving the lower edge on the cushion.
                float top=.5+.5*uv.y;
                p.y-=.082*n.x*n.x*top;
                p.z-=.036*top;
            }
            uv.x=2.*along-1.;
            halfSize=size.xy;
        }
    }else if(part.z==27u){
        // Six joined ribbons form a pierced iron baluster. Open areas
        // stay open in the shadow map without a fragment shader there.
        const vec2 loop[6]=vec2[](vec2(0.,1.),vec2(.82,.64),vec2(1.,-.37),
                                  vec2(0.,-1.),vec2(-1.,-.37),vec2(-.82,.64));
        vec2 knot=loop[(face+int(uv.x>0.))%6];
        p=vec3(knot*(size.xy-(uv.y>0.?vec2(.017,.033):vec2(0.))),0.);
        n=vec3(0.,0.,1.);
    }else if(part.z==28u){
        // Six staggered points and two tips give a small faceted crown.
        // Interpolate the normals so adjacent clumps read as soft leaves.
        const vec2 ring[6]=vec2[](vec2(1.,0.),vec2(.5,.866),vec2(-.5,.866),
                                  vec2(-1.,0.),vec2(-.5,-.866),vec2(.5,-.866));
        int corner=gl_VertexIndex%6;
        int i=(face+int(corner%3==2))%6;
        vec3 q=vec3(ring[i].x,(i%2==0?.32:-.31),ring[i].y);
        if(corner%3==0)q=corner<3?vec3(.19,1.,.06):vec3(-.15,-1.,.11);
        p=q*size;
        n=q/size;
        halfSize=size.xy;
        uv=q.xy;
    }else if(part.z==30u || part.z==31u){
        // Splay the returns of a bay and its trim. Correct the working
        // width of each side sash as well as the shading normal.
        float slope=min(.73,.235*size.x/size.z);
        float offset=(size.z+p.z)*slope;
        p.x-=sign(p.x)*offset;
        if(face<2)halfSize.x-=offset;
        if(face==2 || face==3){
            halfSize.x*=sqrt(1.+slope*slope);
            n.z=slope;
        }
    }
    normal=normalize(basis*n);
    vec3 local=center.xyz+basis*p;
    aboveFloor=local.y;
    origin=local;
    if(paged){
        vec2 base=pagePosition(local.xz,slot);
        origin=vec3(base.x,height+aboveFloor,base.y);
    }else{
        aboveFloor-=buildings[index].floorY;
    }
    // Both charts can step a shop along a hill. Its room starts at the
    // threshold even where the main building datum sits below the shop.
    if(part.z==23u)aboveFloor=p.y+center.w*(2.*.531/.803);
    if(part.z==20u)aboveFloor=p.y+center.w-.18;
    // A narrow kerb leaves the glass flush. With more room the display
    // cases stand 144 mm ahead of the recessed door. The fixing behind
    // the wall varies from 1 to 28 mm and cannot cross this split.
    paneOffset=part.z==23u && size.z>.09?.144:0.;
    style=part.xyz;
    gl_Position=depthPass?shadowPosition(origin):projectObject(origin);
}
