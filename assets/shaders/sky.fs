#version 330
// Reconstruct each sight line in world space. Only camera rotation and
// vertical field of view enter this transform, never the player's location.
uniform vec3 forwardDir, sideDir, upDir, solar, zenith, horizon;
uniform vec2 viewport;
uniform vec3 cloudEye;
uniform vec4 calendar; // day, total days, daylight, time in seconds
uniform vec4 air;      // opacity, lightning, rainbow, realm
out vec4 finalColor;
float hash(vec3 p) {
    p=fract(p*vec3(.1031,.1030,.0973));
    p+=dot(p,p.yxz+33.33);
    return fract((p.x+p.y)*p.z);
}
float stars(vec3 d) {
    // Stars live on the celestial sphere. Rotate around the orbital pole.
    float a=calendar.x*6.2831853;
    d.xy=mat2(cos(a),sin(a),-sin(a),cos(a))*d.xy;
    vec3 grid=d*96.;
    vec3 id=floor(grid);
    float h=hash(id);
    vec3 offset=.18+.64*vec3(hash(id+1.),hash(id+2.),hash(id+3.));
    float size=.085+.15*pow(h,20.);
    return step(.88,h)*(1.-smoothstep(.01,size,length(fract(grid)-offset)))*(.82+.18*sin(2.*calendar.w+80.*h));
}
void main() {
    vec2 p=gl_FragCoord.xy/viewport*2.-1.;
    vec3 d=normalize(forwardDir+p.x*sideDir+p.y*upDir);
    float day=calendar.z,clock=calendar.w;
    float sun=length(d-solar),moon=length(d+solar);
    float crossing=mod(calendar.y,24.)-12.25;
    float eclipse=1.-smoothstep(.006,.045,abs(crossing));
    float night=max(1.-smoothstep(-.16,.11,solar.y),eclipse);
    vec3 sky=mix(horizon,zenith,smoothstep(-.04,.89,d.y));
    sky=mix(sky,vec3(.04,.06,.12),.86*eclipse);
    if(air.w==1.) sky=mix(sky,vec3(.50,.35,.82),.24);
    if(air.w==3.) { sky=mix(vec3(.32,.08,.42),vec3(.04,.015,.11),max(0.,d.y)); night=1.; }
    float upper=smoothstep(-.04,.08,d.y);
    if(night>.001) {
        sky+=stars(d)*upper*night*vec3(.85,.89,1.);
        float az=atan(d.x,-d.z);
        float arc=.32+.11*sin(az*4.+clock*.08)+.025*sin(az*17.-clock*.24);
        float curtain=exp(-abs(d.y-arc)*9.)*smoothstep(-.7,.35,-d.z);
        float rays=.65+.22*sin(az*79.+clock*.54)+.13*sin(az*135.-clock);
        sky+=mix(vec3(.05,.70,.53),vec3(.47,.16,.71),smoothstep(arc,arc+.2,d.y))
             *curtain*rays*upper*night*(.55+.45*cos(calendar.y*2.7));
    }
    if(solar.y>-.11 && air.w!=3.) {
        vec3 fire=mix(vec3(1.,.51,.18),vec3(1.,.98,.8),smoothstep(.0,.45,solar.y));
        sky+=fire*(.25*exp(-sun*4.5)+.57*exp(-sun*21.));
        sky=mix(sky,fire,1.-smoothstep(.064,.067,sun));
        if(eclipse>0.){
            vec3 mask=normalize(solar+vec3(crossing*4.,0.,0.));
            sky=mix(sky,vec3(.02,.025,.045),1.-smoothstep(.064,.066,length(d-mask)));
        }
    }
    if(solar.y<.09 && air.w!=3.) {
        sky+=vec3(.18,.22,.35)*exp(-moon*14.);
        if(moon<.052){
            vec3 tangent=normalize(cross(solar,vec3(0,0,1)));
            vec2 uv=vec2(dot(tangent,d),dot(cross(tangent,solar),d))/.052;
            float phase=(floor(calendar.y)+.5)*.78539816;
            float face=uv.x*sin(phase)+sqrt(max(0.,1.-dot(uv,uv)))*cos(phase);
            float rock=.9+.1*hash(vec3(floor(uv*10.),0.));
            sky=mix(vec3(.08,.11,.17),rock*vec3(.84,.9,1.),smoothstep(-.03,.03,face));
        }
    }
    float bow=(moon-.712)*28.;
    sky+=air.z*upper*exp(-bow*bow)*(.5+.5*cos(vec3(0.,2.,4.)+bow*3.))*.35;
    sky=mix(sky,vec3(.37,.45,.54)*(.38+.62*day),air.x);
    if(air.w==1. && abs(d.y)>.001) {
        // Intersect three banks below the floating islands. World coordinates
        // wrap in whole cells when the camera rebases across a chunk edge.
        for(int i=0;i<3;i++){
            float drift=clock*(.23+.065*float(i));
            float height=2.+float(i)*3.;
            float along=(height-cloudEye.y)/d.y;
            if(along<0.) continue;
            vec2 grid=(cloudEye.xz+d.xz*along+vec2(drift,.6*drift))/(exp2(4.-float(i)));
            vec2 cells=vec2(4096./(exp2(4.-float(i))));
            float density=hash(vec3(mod(floor(grid),cells),float(i)));
            vec3 tint=mix(vec3(.23,.27,.54),vec3(.90,.92,1.),day);
            float alpha=(.27+.54*density)*(1.-smoothstep(260.,680.,along));
            sky=mix(sky,tint*(.81+.08*float(i)),alpha);
        }
    }
    if(air.w==2.) sky=mix(vec3(.25,.04,.02),vec3(.034,.009,.031),smoothstep(0.,.78,d.y));
    finalColor=vec4(sky+air.y,1.);
}
