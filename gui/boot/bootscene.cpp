// The loading screen's painter (D-309). The hourglass shader is the
// boot-sequence mockup's in desktop GLSL 1.20, and its droplets are computed
// for every pixel; text becomes textured quads at whole device pixels.
#include "bootscene.h"
#include <QFont>
#include <QFontMetricsF>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <QPainter>
#include <QVector3D>

namespace Boot {

namespace {
// The 256-unit icon tile at two pixels per unit, with 32 units around it for
// the hourglass, which reaches past the tile while it turns.
constexpr int IconPixels = 640;
constexpr double TextWidth = 420, TitleHeight = 60, CaptionHeight = 34;

const char *vertexSource = R"(
attribute vec2 p;
attribute vec2 q;
varying vec2 v;
void main(){ v=q; gl_Position=vec4(p,0.,1.); })";

const char *iconSource = R"(
uniform float theta, phi, f0, f1;
const float C=56., H=72., PI=3.14159265, R=109.02;
vec3 model(vec3 v){
  float c=.9249, s=.3802;
  float y1=v.y*c+v.z*s, z1=-v.y*s+v.z*c;
  return vec3(v.x, y1*cos(phi)+z1*sin(phi), -y1*sin(phi)+z1*cos(phi));
}
float radius(float y){ return C*.5*(exp(y/C)+exp(-y/C)); }
float dist(vec3 p){ return length(p.xz)-radius(p.y); }
vec2 unroll(vec2 q){ vec2 d=q-vec2(128.,124.); return vec2(d.x*.996+d.y*.087, -d.x*.087+d.y*.996); }
bool wet(float y){
  float up=cos(phi)>=0.?1.:-1.;
  float side=y>=0.?1.:-1.;
  float f=side>0.?f0:f1;
  float base=side==up?0.:-up*H, top=base+up*H*f;
  return f>.002 && y>=min(base,top)-.01 && y<=max(base,top)+.01;
}
void main(){
  vec2 q=vec2(gl_FragCoord.x, 640.-gl_FragCoord.y)*.5-32.;
  vec2 s=unroll(q);
  vec3 o=model(vec3(s.x,-s.y,150.)), d=model(vec3(0.,0.,-1.));
  float grad=clamp((q.y-60.)/150.,0.,1.);
  vec2 b=abs(q-128.)-vec2(72.);
  float tile=clamp(.5-(length(max(b,0.))+min(max(b.x,b.y),0.)-48.)*2.,0.,1.);
  if(tile<=0. && length(s)>140.){ gl_FragColor=vec4(0.); return; }
  vec3 col=mix(vec3(.169,.196,.255),vec3(.078,.09,.118),q.y/256.);
  float hit=1e4, a=0., fa=dist(o);
  for(int i=1;i<=150;i++){
    float t=float(i)*2., ft=dist(o+d*t);
    if(fa*ft<=0. && fa!=ft){
      float lo=a, hi=t;
      for(int k=0;k<10;k++){ float m=.5*(lo+hi); if(dist(o+d*m)*fa>0.) lo=m; else hi=m; }
      if(abs((o+d*hi).y)<=H){ hit=hi; break; }
    }
    a=t; fa=ft;
  }
  if(hit<1e4){
    vec3 p=o+d*hit;
    float r=length(p.xz);
    vec3 n=normalize(vec3(p.x/r, -(exp(p.y/C)-exp(-p.y/C))*.5, p.z/r));
    float facing=dot(n,-d);
    float light=.84+.22*abs(facing);
    bool inside=facing<0.;
    if(wet(p.y)) col=(p.y>=0.?mix(vec3(.64,.5,.95),vec3(.33,.25,.69),grad):mix(vec3(.59,.84,.99),vec3(.11,.33,.78),grad))*(inside?.9:1.);
    else col=inside?vec3(.135,.165,.235):mix(vec3(.2,.24,.33),vec3(.15,.19,.27),grad);
    col*=light;
    if(q.x<128.){
      float u=(atan(p.z,p.x)-theta)/(2.*PI)*12., v=(p.y+H)/(2.*H)*6.;
      float su=2.*PI*r/12., fu=fract(u), fv=fract(v);
      float e=min(min(min(fu,1.-fu)*su, min(fv,1.-fv)*24.), abs(fu-fv)*su*24./length(vec2(su,24.)));
      col=mix(col,wet(p.y)?vec3(.063,.125,.278):vec3(.93,.95,1.),1.-smoothstep(.35,1.,e));
    }
  }
  if(abs(d.y)>.001){
    float up=cos(phi)>=0.?1.:-1.;
    for(int i=0;i<2;i++){
      float side=i==0?1.:-1., f=i==0?f0:f1;
      float base=side==up?0.:-up*H, L=base+up*H*f;
      float t=(L-o.y)/d.y;
      if(f>.02 && f<.98 && t<hit && length((o+d*t).xz)<=radius(L)) { col=i==0?vec3(.76,.66,.98):vec3(.71,.87,.99); hit=t; }
    }
  }
  // Premultiplied: the tile is the ground, the hourglass covers it and more.
  vec4 sum=hit<1e4?vec4(col,1.):vec4(col*tile,tile);
  if(abs(d.y)>.001){
    for(int i=0;i<2;i++){
      float y=i==0?H:-H, t=(y-o.y)/d.y;
      vec3 p=o+d*t;
      float g=length(p.xz)-R;
      vec2 sx=unroll(q+vec2(.5,0.)), sy=unroll(q+vec2(0.,.5));
      vec3 ox=model(vec3(sx.x,-sx.y,150.)), oy=model(vec3(sy.x,-sy.y,150.));
      vec2 px=(ox+d*((y-ox.y)/d.y)).xz, py=(oy+d*((y-oy.y)/d.y)).xz;
      float w=length(vec2(length(px)-R-g, length(py)-R-g))*2.;
      float cover=clamp(2.6-abs(g)/max(w,.001),0.,1.);
      // Seen edge-on, the plane says little about the rim's ends; its width does.
      cover*=clamp((R+1.2-abs(s.x))*2.,0.,1.);
      if(t<hit+4.) sum=mix(sum,vec4(.9,.95,1.,1.),cover);
    }
  }
  sum.rgb=mix(sum.rgb,vec3(1.,.8,.12)*sum.a,clamp(2.5-abs(q.x-128.)*1.5,0.,1.));
  gl_FragColor=sum;
})";

// The droplets: what is left of the picture, in the alpha channel.
const char *meltSource = R"(
uniform vec3 drops[14];
uniform float boost;
varying vec2 v;
void main(){
  float f=boost;
  for(int i=0;i<14;i++){ vec2 d=v-drops[i].xy; f+=drops[i].z*drops[i].z/(dot(d,d)+1.)*.6; }
  gl_FragColor=vec4(0.,0.,0.,1.-clamp((f-.9)*6.,0.,1.));
})";

// The dark ground; the grain is below one grey level and hides banding.
const char *backSource = R"(
varying vec2 v;
void main(){
  float t=clamp(length(v-vec2(640.,314.))/434.,0.,1.);
  float grain=fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453)-.5;
  gl_FragColor=vec4(mix(vec3(44.,52.,69.),vec3(20.,23.,30.),t)/255.+grain/255.,1.);
})";

const char *pictureSource = R"(
uniform sampler2D tex;
uniform float alpha;
varying vec2 v;
void main(){ gl_FragColor=texture2D(tex,v)*alpha; })";

const char *barSource = R"(
uniform float progress, pixel;
varying vec2 v;
void main(){
  vec2 inside=clamp(min(v,vec2(280.,3.)-v)/pixel+.5,0.,1.);
  float shape=inside.x*inside.y, on=clamp((280.*progress-v.x)/pixel+.5,0.,1.);
  vec3 fill=mix(vec3(76.,154.,255.),vec3(169.,77.,255.),clamp(v.x/280.,0.,1.))/255.;
  gl_FragColor=vec4(mix(vec3(50.,58.,74.)/255.,fill,on)*shape,shape);
})";

// Multiplies what is already there: the window's rounded corners, and the
// fade that replaces the droplets under reduced motion.
const char *cornerSource = R"(
uniform float radius, alpha;
varying vec2 v;
void main(){ gl_FragColor=vec4(0.,0.,0.,alpha*clamp(radius-length(v)+.5,0.,1.)); })";

QImage textImage(const QString &text, double scale, double pixels, int weight, double height, double baseline, QColor colour)
{
    QImage image(int(std::ceil(TextWidth * scale)), int(std::ceil(height * scale)), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QFont font(QStringLiteral("Segoe UI"));
    font.setPixelSize(std::max(1, int(std::lround(pixels * scale))));
    font.setWeight(QFont::Weight(weight));
    const QPointF at(std::round((image.width() - QFontMetricsF(font).horizontalAdvance(text)) / 2), std::round(baseline * scale));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setFont(font);
    painter.setPen(colour);
    painter.drawText(at, text);
    painter.end();
    return image;
}
} // namespace

Scene::Scene() = default;

Scene::~Scene()
{
    for (auto &texture : captions) drop(texture);
    drop(title);
}

bool Scene::initialize()
{
    initializeOpenGLFunctions();
    const auto build = [this](std::unique_ptr<QOpenGLShaderProgram> &program, const char *fragment) {
        program = std::make_unique<QOpenGLShaderProgram>();
        // The disk cache spares later starts the driver's compile time.
        program->addCacheableShaderFromSourceCode(QOpenGLShader::Vertex, vertexSource);
        program->addCacheableShaderFromSourceCode(QOpenGLShader::Fragment, fragment);
        program->bindAttributeLocation("p", 0);
        program->bindAttributeLocation("q", 1);
        if (program->link()) return true;
        error = program->log();
        return false;
    };
    return build(back, backSource) && build(picture, pictureSource) && build(bar, barSource) && build(corner, cornerSource) &&
           build(icon, iconSource) && build(melt, meltSource);
}

Scene::Texture Scene::upload(const QImage &source)
{
    Texture texture;
    if (source.isNull()) return texture;
    const QImage image = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    glGenTextures(1, &texture.id);
    glBindTexture(GL_TEXTURE_2D, texture.id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width(), image.height(), 0, GL_BGRA, GL_UNSIGNED_BYTE, image.constBits());
    texture.size = image.size();
    return texture;
}

void Scene::drop(Texture &texture)
{
    if (texture.id) glDeleteTextures(1, &texture.id);
    texture = {};
}

void Scene::resize(QSize wanted)
{
    if (wanted == size) return;
    size = wanted;
    const double wantedScale = fixedScale > 0 ? fixedScale : std::min(size.width() / CanvasWidth, size.height() / CanvasHeight);
    if (std::abs(wantedScale - scale) < 1e-3) return;
    scale = wantedScale;
    drop(title);
    title = upload(textImage(QStringLiteral("Surface Evolver"), scale, 34, QFont::DemiBold, TitleHeight, 42, QColor(0xee, 0xf1, 0xf6)));
    captions.resize(names.isEmpty() ? StepCount - 1 + OutcomeCount : int(names.size()));
    for (int i = 0; i < int(captions.size()); ++i) {
        drop(captions[i]);
        const QString line = names.isEmpty() ? caption(std::min(i, int(Ready)), std::max(0, i - Ready)) : names[i];
        captions[i] = upload(textImage(line, scale, 15, QFont::Normal, CaptionHeight, 21, QColor(0xb9, 0xc2, 0xd3)));
    }
}

QRectF Scene::placed(double x, double y, double w, double h) const
{
    return {size.width() / 2.0 + (x - CanvasWidth / 2) * scale, size.height() / 2.0 + (y - CanvasHeight / 2) * scale, w * scale, h * scale};
}

void Scene::use(QOpenGLShaderProgram &program)
{
    program.bind();
    program.enableAttributeArray(0);
    program.enableAttributeArray(1);
}

void Scene::quad(QOpenGLShaderProgram &program, const std::array<QPointF, 4> &device, const QRectF &local)
{
    GLfloat p[8], q[8];
    const QPointF corners[4] = {local.topLeft(), {local.x() + local.width(), local.y()},
                                {local.x(), local.y() + local.height()}, {local.x() + local.width(), local.y() + local.height()}};
    for (int i = 0; i < 4; ++i) {
        p[i * 2] = GLfloat(device[i].x() / size.width() * 2 - 1);
        p[i * 2 + 1] = GLfloat(1 - device[i].y() / size.height() * 2);
        q[i * 2] = GLfloat(corners[i].x());
        q[i * 2 + 1] = GLfloat(corners[i].y());
    }
    program.setAttributeArray(0, p, 2);
    program.setAttributeArray(1, q, 2);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Scene::quad(QOpenGLShaderProgram &program, const QRectF &device, const QRectF &local)
{
    const double x0 = device.x(), y0 = device.y(), x1 = x0 + device.width(), y1 = y0 + device.height();
    quad(program, {QPointF(x0, y0), QPointF(x1, y0), QPointF(x0, y1), QPointF(x1, y1)}, local);
}

void Scene::image(GLuint texture, const QRectF &device, double opacity, bool flipped)
{
    use(*picture);
    picture->setUniformValue("tex", 0);
    picture->setUniformValue("alpha", GLfloat(opacity));
    glBindTexture(GL_TEXTURE_2D, texture);
    quad(*picture, device, flipped ? QRectF(0, 1, 1, -1) : QRectF(0, 0, 1, 1));
}

void Scene::paintIcon(const Pose &pose)
{
    if (!iconBuffer) {
        iconBuffer = std::make_unique<QOpenGLFramebufferObject>(IconPixels, IconPixels);
        glBindTexture(GL_TEXTURE_2D, iconBuffer->texture());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    iconBuffer->bind();
    glViewport(0, 0, IconPixels, IconPixels);
    glDisable(GL_BLEND);
    use(*icon);
    icon->setUniformValue("theta", GLfloat(std::fmod(pose.theta, 2 * Pi)));
    icon->setUniformValue("phi", GLfloat(std::fmod(pose.phi, 2 * Pi)));
    icon->setUniformValue("f0", GLfloat(pose.f0));
    icon->setUniformValue("f1", GLfloat(pose.f1));
    quad(*icon, QRectF(QPointF(0, 0), QSizeF(size)), {0, 0, 1, 1});
    glEnable(GL_BLEND);
    glBindTexture(GL_TEXTURE_2D, iconBuffer->texture());
    glGenerateMipmap(GL_TEXTURE_2D);
}

void Scene::draw(const Frame &frame, QSize wanted, GLuint target, double opacity)
{
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    resize(wanted);
    paintIcon(frame.pose);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glViewport(0, 0, size.width(), size.height());
    glDisable(GL_BLEND);
    const QRectF whole(QPointF(0, 0), QSizeF(size));
    const double across = size.width() / scale, down = size.height() / scale;   // the window in mockup units
    use(*back);
    quad(*back, whole, {(CanvasWidth - across) / 2, (CanvasHeight - down) / 2, across, down});
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    image(iconBuffer->texture(), placed(490, 180, 300, 300), 1, true);
    // Text sits on whole device pixels, where its antialiasing was made.
    const auto text = [&](const Texture &texture, double y, double alpha) {
        const QRectF at = placed(0, y, 0, 0);
        image(texture.id, {std::round((size.width() - texture.size.width()) / 2.0), std::round(at.y()),
                           double(texture.size.width()), double(texture.size.height())}, alpha, false);
    };
    text(title, 489, 1);
    const int line = names.isEmpty() && frame.step == Ready ? Ready + frame.outcome : frame.step;
    text(captions[std::clamp(line, 0, int(captions.size()) - 1)], 549, frame.captionMix);
    use(*bar);
    bar->setUniformValue("progress", GLfloat(frame.bar));
    bar->setUniformValue("pixel", GLfloat(1 / scale));
    quad(*bar, placed(499, 589, 282, 5), {-1, -1, 282, 5});
    // What follows multiplies the finished picture, alpha included.
    glBlendFunc(GL_ZERO, GL_SRC_ALPHA);
    if (frame.melt > 0) {
        std::array<QVector3D, DropCount> drops;
        for (int i = 0; i < DropCount; ++i) {
            const Drop drop = dropAt(i, frame.melt);
            drops[i] = QVector3D(float(drop.x * across / 4), float(drop.y * down / 4), float(drop.radius));
        }
        use(*melt);
        melt->setUniformValueArray("drops", drops.data(), DropCount);
        melt->setUniformValue("boost", GLfloat(boostAt(frame.melt)));
        quad(*melt, whole, {0, 0, across / 4, down / 4});
    }
    use(*corner);
    if (opacity < 1) {
        corner->setUniformValue("radius", GLfloat(10));
        corner->setUniformValue("alpha", GLfloat(opacity));
        quad(*corner, QRectF(QPointF(0, 0), QSizeF(size)), {0, 0, 0, 0});
    }
    if (const double r = cornerRadius; r > 0) {
        corner->setUniformValue("radius", GLfloat(r));
        corner->setUniformValue("alpha", GLfloat(1));
        const double w = size.width(), h = size.height();
        quad(*corner, QRectF(0, 0, r, r), {-r, -r, r, r});
        quad(*corner, QRectF(w - r, 0, r, r), {0, -r, r, r});
        quad(*corner, QRectF(0, h - r, r, r), {-r, 0, r, r});
        quad(*corner, QRectF(w - r, h - r, r, r), {0, 0, r, r});
    }
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
}

} // namespace Boot
