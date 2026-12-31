#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec4 frame; // time, submerged, damage, daylight
out vec4 finalColor;
void main(){
    vec2 uv=fragTexCoord;
    vec2 edge=uv*2.-1.;
    if(frame.y>.5) uv+=.003*vec2(sin(uv.y*32.+frame.x*2.),cos(uv.x*23.+frame.x));
    vec3 col=texture(texture0,clamp(uv,.001,.999)).rgb;
    float vignette=smoothstep(.31,2.,dot(edge,edge));
    col*=mix(vec3(.93,.97,1.05),vec3(1.02,1.01,.99),frame.w);
    col*=1.-.16*vignette;
    if(frame.y>.5) col=mix(col,vec3(.005,.15,.25),.26);
    finalColor=vec4(mix(col,vec3(.92,.08,.04),frame.z*(.14+.48*vignette)),1.);
}
