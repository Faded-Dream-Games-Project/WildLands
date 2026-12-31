#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
in vec3 vertexNormal;
uniform mat4 mvp, matModel;
uniform int passId;
uniform vec4 air;   // seconds, daylight, wind, cloud cover
uniform vec2 origin;
flat out float layer;
out vec2 uv;
out vec3 localPos;
out vec3 normal;
out vec4 light;
void main(){
    // The integer part carries the number of additional tile repeats.
    vec2 st=fract(vertexTexCoord)*12.;
    layer=floor(st.x)+12.*floor(st.y);
    uv=fract(st)*(1.+floor(vertexTexCoord));
    vec3 p=vertexPosition;
    localPos=(matModel*vec4(p,1.)).xyz;
    vec2 xz=localPos.xz+origin;
    if(passId==1) {
        float sway=sin(dot(xz,vec2(.72,.41))+air.x*2.7);
        p.x+=sway*(.025+min(abs(air.z),8.)*.012)*(1.-uv.y);
    }
    if(passId==4) {
        p.y+=.028*sin(xz.x*1.1+air.x*1.9)+.018*cos(xz.y*1.7-air.x*1.3);
    }
    light=vertexColor;
    normal=vertexNormal;
    gl_Position=mvp*vec4(p,1.);
}
