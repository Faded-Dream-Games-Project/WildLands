#version 330
uniform sampler2D texture0, scene;
uniform sampler2DArray tiles;
uniform int passId, arrayReady, lavaTile;
uniform vec3 eye, fogColor, ambient;
uniform vec2 origin;
uniform vec4 air, effects; // effects: flash, fog density, underwater, clouds
uniform vec2 viewport;
flat in float layer;
in vec2 uv;
in vec3 localPos;
in vec3 normal;
in vec4 light;  // baked shade/AO, sky, artificial light, source color
out vec4 finalColor;
void main(){
    float t=air.x;
    vec2 p=localPos.xz+origin;
    vec2 cell=uv;
    bool lava=int(layer)==lavaTile;
    bool water=passId==4;
    if(water||lava){
        if(abs(normal.y)<.5) cell.y-=t*(lava?.26:1.55);
        else cell+=vec2(.04*t,.024*t);
    }
    cell=fract(cell);
    vec4 texel;
    if(arrayReady==1) texel=texture(tiles,vec3(cell,layer));
    else texel=texture(texture0,(vec2(mod(layer,16.),floor(layer/16.))+cell)/16.);
    if(texel.a<.08) discard;
    vec3 lamp=light.a<.3?vec3(1.,.61,.26):(light.a<.75?vec3(.76,.38,1.):vec3(.41,1.,.74));
    float flicker=.95+.045*sin(t*9.)+.026*sin(t*17.);
    float shadow=smoothstep(.57,1.42,sin(p.x*.081-t*.28)+cos(p.y*.14-t*.22))*effects.w;
    float sun=air.y*(1.-air.w*.46)*(1.-.19*shadow);
    vec3 sky=mix(vec3(.135,.185,.31),vec3(1.,.99,.96),sun)+effects.x*.78;
    vec3 lit=ambient+sky*light.g+lamp*light.b*flicker*1.28;
    if(passId==2) lit=vec3(lava?flicker*1.2:1.07);
    vec3 color=texel.rgb*light.r*lit;
    float alpha=passId==3?texel.a:1.;
    if(water){
        vec2 wave=vec2(sin(p.x*3.+t*2.+p.y),cos(p.y*4.-t+p.x));
        color+=max(0.,wave.x*wave.y-.72)*sky*.58;
        if(viewport.x>0.){
            vec2 sampleAt=clamp(gl_FragCoord.xy/viewport+wave*.003,vec2(.001),vec2(.999));
            color=mix(texture(scene,sampleAt).rgb,color,.54);
        } else alpha=.68;
    }
    float distanceToEye=length(eye-localPos);
    float fog=1.-exp(-distanceToEye*effects.y);
    vec3 mist=fogColor;
    if(effects.z>.5){
        float caustic=sin(localPos.y+p.x*2.2+t)+sin(p.y*3.1-t*.87);
        color*=vec3(.60,.91,1.)+smoothstep(1.48,1.97,caustic)*.37*light.g;
        fog=1.-exp(-distanceToEye*.081);
        mist=vec3(.028,.22,.35)*(.44+.56*air.y);
    }
    finalColor=vec4(mix(color,mist,fog),alpha);
}
