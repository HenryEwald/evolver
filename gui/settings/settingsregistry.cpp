// gui/settings/settingsregistry.cpp: D-275 setting catalogue (plan appendix).
// Application and Window rows carry their final text here. Engine rows name
// the ActionSpec that changes them; title and summary come from that action so
// the two never drift apart.
#include "settings/settingspec.h"
#include "actions.h"
#include "engine.h"

namespace Settings {

namespace {

const QString evolution=QStringLiteral("Evolve › Evolution");
const QString display=QStringLiteral("Evolve › Display");

QList<Choice> choices(const QList<QPair<QString,QString>> &items)
{
    QList<Choice> list;
    for(const auto &item : items) list.append({item.first,item.second,QString()});
    return list;
}

Spec app(const QString &key,const QString &category,Type type,const QVariant &defaultValue,
         const QString &title,const QString &summary,const QString &icon,const QStringList &pages,
         const QString &keywords=QString())
{
    Spec s;
    s.key=key;s.scope=Scope::Application;s.category=category;s.type=type;s.defaultValue=defaultValue;
    s.title=title;s.summary=summary;s.icon=icon;s.pages=pages;s.keywords=keywords;
    return s;
}

Spec window(const QString &key,Type type,const QVariant &defaultValue,const QString &title,
            const QString &summary,const QString &icon,const QString &keywords=QString())
{
    Spec s=app(key,"viewport",type,defaultValue,title,summary,icon,
               {display,QStringLiteral("viewport HUD")},keywords);
    s.scope=Scope::Window;s.hoverPreview=true;
    return s;
}

// Engine row. The key is "engine/<state path>" when the engine publishes the
// value, otherwise "engine/<action id>".
Spec engine(const QString &actionId,const QString &category,Type type,const QString &statePath,
            const QString &page,const QString &control=QString())
{
    Spec s;
    s.scope=Scope::Engine;s.category=category;s.type=type;s.actionId=actionId;s.statePath=statePath;
    s.key="engine/"+(statePath.isEmpty()?actionId:statePath);
    s.pages={page};
    if(!control.isEmpty()) s.controls={control};
    if(const auto *action=Actions::find(actionId)) {
        s.title=action->title;
        while(s.title.endsWith('.')) s.title.chop(1);
        s.summary=action->summary;s.keywords=action->keywords;s.icon=action->icon;
        s.manualFile=action->manualFile;s.manualAnchor=action->manualAnchor;
    }
    return s;
}

Spec startup(const QString &key,Type type,const QVariant &defaultValue,const QString &title,
             const QString &summary,const QString &control)
{
    Spec s;
    s.key=key;s.scope=Scope::EngineStartup;s.category="startup";s.type=type;s.defaultValue=defaultValue;
    s.title=title;s.summary=summary;s.icon="power";s.controls={control};
    s.pages={QStringLiteral("Window › Engine › Startup options")};
    s.exportable=type!=Type::Path;    // a command file path is machine-local
    return s;
}

QList<Spec> build()
{
    QList<Spec> list;
    Spec s;

    // Appearance
    s=app("theme","appearance",Type::Choice,"system","Theme",
          "Colours of panels, text and the viewport frame.","palette",
          {QStringLiteral("Edit › Preferences › Theme")},"dark light colour color");
    s.choices=choices({{"system","System"},{"dark","Dark"},{"light","Light"}});
    s.preview=Preview::ThemeSwatch;s.hoverPreview=true;list<<s;

    // Motion::resolve maps any value but full/reduced/off to the platform
    // default, stored as "system".
    s=app("appearance/motion","appearance",Type::Choice,"system","Interface motion",
          "How panels, popups and folds move. Reduced fades; Off jumps.","sparkles",
          {QStringLiteral("Edit › Preferences › Appearance")},"animation reduce motion");
    s.choices=choices({{"system","System"},{"full","Full"},{"reduced","Reduced"},{"off","Off"}});
    s.preview=Preview::MotionSwatch;s.legacyKeys={"tutorials/reduceMotion"};list<<s;

    // Numbers
    s=app("display/significantDigits","numbers",Type::Choice,"10","Number display",
          "Digits shown for energies, volumes and other published numbers. The engine's values are unchanged.","hash",
          {QStringLiteral("Edit › Preferences › Number display"),QStringLiteral("Inspector")},"precision significant digits");
    s.choices=choices({{"6","6 digits"},{"10","10 digits"},{"0","Full precision"}});
    s.preview=Preview::NumberSample;list<<s;

    // Workspaces
    s=app("startup/workspace","workspaces",Type::Choice,"explore","Start in",
          "Workspace shown when the program starts.","layout-panel-left",
          {QStringLiteral("Edit › Preferences › Start in")},"startup workspace design explore");
    s.choices=choices({{"explore","Explore / Evolve"},{"design","Design"}});list<<s;
    list<<app("workspace/evolve/rail","workspaces",Type::Bool,false,"Evolve panel rail",
              "Show the icon rail beside Evolve's panels.","panel-left",
              {QStringLiteral("Window › Drawer")},"icons sidebar");

    // Updates (D-314)
    s=app("updates/mode","updates",Type::Choice,"auto","New versions",
          "What happens when a new version is published. Installing always waits for you.","download",
          {},"update download automatic notify check version release");
    s.choices=choices({{"auto","Download in the background"},{"notify","Only tell me"},{"off","Do nothing"}});
    s.legacyKeys={"updates/automatic"};list<<s;
    s=app("updates/channel","updates",Type::Choice,"match","Versions to offer",
          "Betas come earlier and are less tested than releases.","layers",{},"update beta stable release channel");
    s.choices=choices({{"match","Like the installed version"},{"stable","Releases only"},{"beta","Releases and betas"}});list<<s;

    // Viewport, per window. Choice values follow ViewPresentation's JSON names.
    s=window("viewport/style",Type::Choice,"engine","Visual style","How the surface is drawn in this window.","eye",
             "shaded wireframe hidden line render");
    s.choices=choices({{"engine","Engine"},{"shaded","Shaded"},{"shaded_edges","Shaded with edges"},
                       {"wireframe","Wireframe"},{"hidden_line","Hidden line"}});
    // Task 20: the Visual style preview shows each style's icon.
    for(auto &c : s.choices) c.icon=c.value=="engine"?QStringLiteral("eye"):"style-"+QString(c.value).replace('_','-');
    s.preview=Preview::ImageChoice;list<<s;
    s=window("viewport/lighting",Type::Choice,"studio","Lighting",
             "Studio uses soft key and fill lights; Legacy matches the classic Evolver look.","sun","light");
    s.choices=choices({{"studio","Studio"},{"legacy","Legacy"}});list<<s;
    list<<window("viewport/gradientBackground",Type::Bool,true,"Gradient background",
                 "Shade the viewport background from top to bottom.","blend","background");
    list<<window("viewport/edgeClasses",Type::Bool,false,"Edge classes",
                 "Colour edges by role: boundary, triple and fixed.","ev-mesh","edge color");
    list<<window("viewport/vertexMarkers",Type::Bool,false,"Vertex markers","Draw a dot at each vertex.","circle-dot","points");
    list<<window("viewport/orientationTint",Type::Bool,false,"Orientation tint",
                 "Tint facet backs so inside and outside differ.","contrast","back face");
    list<<window("viewport/xray",Type::Bool,false,"X-ray","See through facets to hidden edges.","ev-ghost","transparent");
    list<<window("viewport/grid",Type::Bool,false,"Ground grid","Draw a reference grid under the model.","grid-3x3","floor");
    s=window("viewport/shrink",Type::Real,0.0,"Element shrink",
             "Shrink each facet toward its centre to see the mesh.","box","explode");
    s.minimum=0;s.maximum=0.3;s.step=0.05;s.hoverPreview=false;list<<s;
    list<<app("viewport/constraintSurfaces","viewport",Type::Bool,true,"Show constraint surfaces",
              "Draw a model's constraints, such as tank walls, when it loads. A change applies when the engine next starts.",
              "ev-wall",{QStringLiteral("Display panel › Constraint surfaces")},"constraints walls tank vanes surfaces default");
    list<<app("viewport/remember","viewport",Type::Bool,true,"Remember view style",
              "New windows start with the last visual style, lighting and flags.","pin",
              {display});
    // Task 10: what "Remember view style" keeps; a new window starts from these.
    s=app("viewport/defaultStyle","viewport",Type::Choice,"engine","Default visual style",
          "Visual style a new window starts with.","eye",{display},"remembered new window");
    s.choices=choices({{"engine","Engine"},{"shaded","Shaded"},{"shaded_edges","Shaded with edges"},
                       {"wireframe","Wireframe"},{"hidden_line","Hidden line"}});list<<s;
    s=app("viewport/defaultLighting","viewport",Type::Choice,"studio","Default lighting",
          "Lighting a new window starts with.","sun",{display},"remembered new window");
    s.choices=choices({{"studio","Studio"},{"legacy","Legacy"}});list<<s;
    list<<app("viewport/defaultFlags","viewport",Type::Text,QStringLiteral("gradientBackground"),"Default display options",
              "Display options a new window starts with, as a comma list.","settings-2",{display},
              "remembered new window gradient grid xray");
    s=app("viewport/defaultShrink","viewport",Type::Real,0.0,"Default element shrink",
          "Element shrink a new window starts with.","box",{display},"remembered new window");
    s.minimum=0;s.maximum=0.3;s.step=0.05;list<<s;
    s=app("viewport/mousePreset","viewport",Type::Choice,"evolver","Mouse preset",
          "Which buttons orbit, pan and zoom.","mouse",{QStringLiteral("View › Camera › Mouse preset")},
          "navigation orbit pan zoom fusion ansys");
    s.choices=choices({{"evolver","Evolver"},{"fusion","Fusion 360"},{"ansys","Ansys"}});
    s.preview=Preview::MouseMap;list<<s;
    list<<app("viewport/animateViews","viewport",Type::Bool,true,"Animate view changes",
              "Standard views and Fit move smoothly instead of jumping.","move-3d",
              {QStringLiteral("View › Camera")});
    list<<app("viewport/hudCollapsed","viewport",Type::Bool,false,"Collapse viewport controls",
              "Start with the viewport HUD folded.","chevron-down",{QStringLiteral("viewport HUD")});

    // Console
    list<<app("console/autoFold","console",Type::Bool,true,"Fold long output",
              "Fold command output longer than a screen.","fold-vertical",
              {QStringLiteral("Console › Context menu")});
    list<<app("console/history","console",Type::Action,QVariant(),"Command history",
              "Commands kept between sessions. Clear removes them.","history",{QStringLiteral("Console")});
    s=app("console/geminiKey","console",Type::Secret,QString(),"AI help key",
          "Key used by Console AI help. Stored on this computer only.","key-round",
          {QStringLiteral("Console › AI help")},"gemini api");
    s.exportable=false;list<<s;

    // Editor
    list<<app("ide/minimap","editor",Type::Bool,true,"Minimap",
              "Show a narrow overview of the file beside the editor.","map",
              {QStringLiteral("Editor › Settings")});
    s=app("ide/math","editor",Type::Choice,"preview","Math view","Show expressions as formatted math.","sigma",
          {QStringLiteral("Editor › Settings › Math view")},"formula latex");
    s.choices=choices({{"off","Off"},{"preview","Preview"},{"edit","Rendered while editing"}});list<<s;

    // Tutorials. The player stores "coach" or "panel" (gui/tutorial/player.cpp).
    s=app("tutorials/presentation","tutorials",Type::Choice,"coach","Presentation mode",
          "Larger tutorial cards and pointer, for teaching on a projector.","presentation",
          {QStringLiteral("Help › Tutorials")},"projector teaching");
    s.choices=choices({{"coach","Coach"},{"panel","Panel"}});list<<s;

    // Design
    list<<app("design/skipSaveWarnings","design",Type::Bool,false,"Skip save warnings",
              "Save Design files without the check summary.","ev-save",{QStringLiteral("Design › Save")});
    list<<app("design/propertiesCollapsed","design",Type::Bool,false,"Collapse properties",
              "Start with the Design properties panel folded.","panel-right",
              {QStringLiteral("Design › Properties")});

    // Automation: one summary row for every automation/* key.
    list<<app("automation/*","automation",Type::Action,QVariant(),"Automation",
              "Agent attachment, consent level and compute budgets. Edit opens the Automation dialog.","shield",
              {QStringLiteral("Edit › Preferences › Automation")},"agent mcp consent budget");

    // Engine: solver
    list<<engine("evolve.conjugate_gradient","solver",Type::Bool,"solver.conjugate_gradient",evolution,"solverConjGradBox");
    list<<engine("evolve.ribiere","solver",Type::Bool,"solver.ribiere",evolution,"solverRibiereBox");
    list<<engine("evolve.check_increase","solver",Type::Bool,"solver.check_increase",evolution,"solverCheckIncreaseBox");
    list<<engine("evolve.normalize_force","solver",Type::Bool,"solver.area_normalization",evolution,"solverAreaNormBox");
    list<<engine("evolve.jiggle","solver",Type::Bool,"solver.jiggle",evolution,"solverJiggleBox");
    list<<engine("evolve.jiggle_temperature","solver",Type::Real,"solver.jiggle_temperature",evolution,"solverToggleGroup");
    list<<engine("evolve.runge_kutta","solver",Type::Bool,"solver.runge_kutta",evolution,"solverRungeKuttaBox");
    list<<engine("evolve.diffusion","solver",Type::Bool,"solver.diffusion",evolution,"solverDiffusionBox");
    list<<engine("evolve.diffusion_coefficient","solver",Type::Real,"solver.diffusion_coefficient",evolution,"solverToggleGroup");
    list<<engine("evolve.optimize","solver",Type::Real,"solver.scale_limit",evolution,"solverScaleGroup");
    for(auto &row : list) if(row.category=="solver" && row.type==Type::Bool) row.preview=Preview::SolverSketch;

    // Engine: topology. Enabling autopop or autochop can change the mesh at once.
    for(const QString word : {"autopop","autopop_quartic","autochop","immediate_autopop","star_finagling",
                              "force_deletion","pop_disjoin","pop_enjoin","pop_to_edge","pop_to_face",
                              "kraynikpopvertex","kraynikpopedge"}) {
        s=engine("evolve."+word,"topology",Type::Bool,"topology_settings."+word,evolution,"topologyState_evolve."+word);
        if(word=="autopop" || word=="autochop") s.preview=Preview::SolverSketch;
        list<<s;
    }
    list<<engine("evolve.autochop_length","topology",Type::Real,"topology_settings.autochop_length",evolution,
                 "topologyState_evolve.autochop_length");

    // Engine: numerics
    for(const QString word : {"estimate","post_project","normal_motion","old_area","approx_curv"})
        list<<engine("numeric."+word,"numerics",Type::Bool,"numeric_settings."+word,evolution,"numericState_"+word);
    list<<engine("evolve.gravity","numerics",Type::Real,QString(),evolution,"solverControl_evolve.gravity");
    list<<engine("evolve.gravity_toggle","numerics",Type::Bool,QString(),evolution,"solverControl_evolve.gravity_toggle");

    // Engine: display (show_trans flips, clipping, periodic copies)
    for(const auto &flip : QList<QPair<QString,QString>>{{"edges_shown","display.edges"},
            {"triple_edges_shown","display.triple_edges"},{"bounding_box","display.bounding_box"},
            {"boundary_facets","display.boundary_facets"},{"no_wall","display.wall_facets"},
            {"ridge_colors","display.ridge_colors"}})
        list<<engine(flip.second,"engineDisplay",Type::Bool,"display."+flip.first,display);
    list<<engine("display.clip_view","engineDisplay",Type::Bool,"display.clip_view",display);
    list<<engine("display.slice_view","engineDisplay",Type::Bool,"display.slice_view",display);
    s=engine("display.torus_mode","engineDisplay",Type::Choice,"display.torus_display_mode",display,"displayTorusMode");
    s.choices=choices({{"raw_cells","Raw cells"},{"clipped_cells","Clipped cells"},{"connected_cells","Connected cells"}});
    s.defaultValue="raw_cells";list<<s;
    s=engine("display.transform_depth","engineDisplay",Type::Int,"display.transform_depth",display,"displayTransformDepth");
    s.minimum=0;s.maximum=64;list<<s;

    // Engine startup. The Startup options dialog keeps no keys of its own (it
    // reads the running engine options), so these keys hold the values waiting
    // for a restart. Quantity choices are the dialog's spellings, "default" for none.
    list<<startup("engineStartup/commandFile",Type::Path,QString(),"Command file",
                  "Commands the engine runs after loading a model.","startupCommandFile");
    s=startup("engineStartup/quantities",Type::Choice,"default","Named quantities",
              "Convert built-in energies to named quantities at load.","startupQuantities");
    s.choices=choices({{"default","Default: convert when needed"},{"-a","Auto convert when needed (-a)"},
                       {"-a-","Never auto convert (-a-)"},{"-q","Convert everything at load (-q)"}});list<<s;
    s=startup("engineStartup/threads",Type::Int,
              std::clamp(kDefaultEngineThreads,1,std::max(1,QThread::idealThreadCount())),"Threads",
              "Worker threads for energies and quantities (`-p`).","startupThreads");
    s.minimum=0;s.maximum=256;list<<s;
    return list;
}

} // namespace

const QList<Category> &categories()
{
    static const QList<Category> list={
        {"appearance","Appearance","palette",false},
        {"numbers","Numbers","hash",false},
        {"workspaces","Workspaces","layout-panel-left",false},
        {"viewport","Viewport and navigation","move-3d",false},
        {"console","Console","terminal",false},
        {"editor","Editor","file-code",false},
        {"tutorials","Tutorials and help","graduation-cap",false},
        {"design","Design","ev-sketch",false},
        {"automation","Automation and agent","shield",false},
        {"updates","Updates","download",false},
        {"solver","Solver","ev-solve",true},
        {"topology","Topology","ev-mesh",true},
        {"numerics","Numerics","sigma",true},
        {"engineDisplay","Display (engine)","eye",true},
        {"startup","Engine startup","power",true}};
    return list;
}

const QList<Spec> &all()
{
    static const QList<Spec> list=build();
    return list;
}

const Spec *find(const QString &key)
{
    for(const auto &s : all()) if(s.key==key) return &s;
    return nullptr;
}

QList<const Spec *> inCategory(const QString &category)
{
    QList<const Spec *> list;
    for(const auto &s : all()) if(s.category==category) list.append(&s);
    return list;
}

QList<const Spec *> onPage(const QString &page)
{
    QList<const Spec *> list;
    for(const auto &s : all())
        for(const auto &p : s.pages) if(p==page || p.startsWith(page+QStringLiteral(" › "))) { list.append(&s);break; }
    return list;
}

QString scopeBadge(Scope scope)
{
    switch(scope) {
    case Scope::Application: return QStringLiteral("All windows");
    case Scope::Window: return QStringLiteral("This window");
    case Scope::Engine: return QStringLiteral("Engine · this model");
    case Scope::EngineStartup: return QStringLiteral("Restart engine");
    }
    return QString();
}

QString scopeIcon(Scope scope)
{
    switch(scope) {
    case Scope::Application: return QStringLiteral("monitor");
    case Scope::Window: return QStringLiteral("app-window");
    case Scope::Engine: return QStringLiteral("cpu");
    case Scope::EngineStartup: return QStringLiteral("power");
    }
    return QString();
}

} // namespace Settings

namespace Settings {

QString scopeId(Scope scope)
{
    switch(scope) {
    case Scope::Application: return QStringLiteral("application");
    case Scope::Window: return QStringLiteral("window");
    case Scope::Engine: return QStringLiteral("engine");
    case Scope::EngineStartup: return QStringLiteral("engine_startup");
    }
    return QString();
}

bool agentWritable(const Spec &spec)
{
    return spec.category!=QLatin1String("automation") && spec.type!=Type::Secret && spec.type!=Type::Action;
}

} // namespace Settings
