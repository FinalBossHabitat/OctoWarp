#include "blocks/specs.h"
#include "base/lang.h"

// Blocks of the extensions that OctoWarp has built in.
static QSet<QString> nativeIds;
bool isNative(const QString &id) { return nativeIds.contains(id); }
void defineNatives() {
  // These have their blocks in the standard categories, see specs.cpp.
  nativeIds << "lmsTempVars2" << "stretch" << "truefantommath" << "lmsclonesplus";
  auto add = [](const char *id, const char *name, const char *color, const char *lines) {
    nativeIds << id;
    defineCategory(id, name, QColor(color), lines, true);
  };
  const char *fonts = "Sans Serif|Serif|Handwriting|Marker|Curly|Pixel|Scratch|random font=Random";
  add("text", "Animated Text", "#9966ff", QString(R"(
!c text_setText show text {TEXT:t=Welcome to my project!}
!c text_animateTextInput {ANIMATE:m=text_menu_twAnimate} text {TEXT:t=Here we go!}
.c text_animateText [ANIMATE:type|rainbow|zoom] text {TEXT:t=Here we go!}
!c text_clearText show sprite
-
!c text_setFontInput set font to {FONT:m=text_menu_twFont}
.c text_setFont set font to [FONT:%1]
!c text_setColor set text color to {COLOR:c=#575e75}
!c text_setWidthInput set width to {WIDTH:n=200} aligned {ALIGN:m=text_menu_twAlign}
.c text_setWidth set width to {WIDTH:n=200} aligned [ALIGN:left|center|right]
!c text_setOutlineWidth set outline width to {WIDTH:n=1}
!c text_setOutlineColor set outline color to {COLOR:c=#000000}
-
!c text_addLine add line {TEXT:t=Hello!}
!c text_setAlignment align text to {ALIGN:m=text_menu_twAlign}
!c text_setWidthValue set width to {WIDTH:n=200}
!c text_resetWidth reset text width
!c text_startAnimate start {ANIMATE:m=text_menu_twAnimate} animation
!c text_animateUntilDone animate {ANIMATE:m=text_menu_twAnimate} until done
!b text_isAnimating is animating?
!c text_setTypeDelay set typing delay to {NUM:n=0.1} seconds
!b text_textActive is showing text?
!r text_getDisplayedText displayed text
!r text_getTextAttribute text [ATTRIBUTE:font|color|width|outline color|outline width|alignment]
)").arg(fonts).toUtf8().constData());
  add("xeltallivclipblend", "Clipping & Blending", "#9966ff", R"(
!c xeltallivclipblend_setClipbox set clipping box x1: {X1:n=0} y1: {Y1:n=0} x2: {X2:n=100} y2: {Y2:n=100}
!c xeltallivclipblend_clearClipbox clear clipping box
!r xeltallivclipblend_getClipbox clipping box {PROP:m=xeltallivclipblend_menu_props}
-
!c xeltallivclipblend_setBlend2 use {BLENDMODE:m=xeltallivclipblend_menu_blends2} blending
!r xeltallivclipblend_getBlend blending
)");
  add("SPtintOnly", "Tint", "#9966ff", R"(
c SPtintOnly_tintSprite set tint of {TARGET:m=SPtintOnly_menu_TARGETS} to {COLOR:c=#ff8080}
)");
  add("spritevfx", "Sprite VFX", "#e64980", R"(
!c spritevfx_setEffect set VFX {EFFECT:m=spritevfx_menu_effect} to {VALUE:n=50}
!c spritevfx_changeEffect change VFX {EFFECT:m=spritevfx_menu_effect} by {VALUE:n=10}
!r spritevfx_getEffect VFX {EFFECT:m=spritevfx_menu_effect}
!c spritevfx_animateEffect animate VFX {EFFECT:m=spritevfx_menu_effect} to {VALUE:n=100} in {SECS:n=1} secs [EASE:smooth|linear]
-
!c spritevfx_setColor set {COLORTYPE:m=spritevfx_menu_colorType} color to {COLOR:c=#ffd43b}
!r spritevfx_getColor {COLORTYPE:m=spritevfx_menu_colorType} color
!c spritevfx_setParam set VFX setting {PARAM:m=spritevfx_menu_param} to {VALUE:n=10}
!r spritevfx_getParam VFX setting {PARAM:m=spritevfx_menu_param}
!c spritevfx_animateParam animate VFX setting {PARAM:m=spritevfx_menu_param} to {VALUE:n=100} in {SECS:n=1} secs [EASE:smooth|linear]
!c spritevfx_setGradientSource set gradient map source to {SOURCE:m=spritevfx_menu_gradientSource}
-
!c spritevfx_clearEffects clear VFX effects
c spritevfx_clearAllEffects clear VFX effects of all sprites
.b spritevfx_isWorking VFX shaders working?
.r spritevfx_getError VFX shader error
)");
  add("skyhigh173JSON", "JSON", "#3271d0", R"(
b skyhigh173JSON_json_is_valid is JSON {json:t={"key":"value"}} valid?
b skyhigh173JSON_json_is is JSON {json:t=} {types:m=skyhigh173JSON_menu_types} ?
r skyhigh173JSON_json_new new {json:m=skyhigh173JSON_menu_types}
r skyhigh173JSON_json_get_all all {Stype:m=skyhigh173JSON_menu_get_all} of {json:t=}
b skyhigh173JSON_json_has_key {json:t=} contains key {key:t=key} ?
b skyhigh173JSON_json_has_value {json:t=} contains value {value:t=scratch} ?
r skyhigh173JSON_json_minify minify {json:t=}
r skyhigh173JSON_json_length length of {json:t=}
r skyhigh173JSON_json_get get {item:t=key} in {json:t=}
r skyhigh173JSON_json_set set {item:t=key} to {value:t=value} in {json:t=}
r skyhigh173JSON_json_delete delete {item:t=key} in {json:t=}
r skyhigh173JSON_json_merge merge {json1:t=} with {json2:t=}
-
r skyhigh173JSON_json_array_get item {item:n=1} of array {json:t=}
r skyhigh173JSON_json_array_push add {item:t=thing} to array {json:t=}
r skyhigh173JSON_json_array_set replace item {pos:n=1} of {json:t=} with {item:t=thing}
r skyhigh173JSON_json_array_insert insert {item:t=thing} at {pos:n=1} of array {json:t=}
r skyhigh173JSON_json_array_delete delete item {item:n=1} of array {json:t=}
r skyhigh173JSON_json_array_remove_all delete all {item:t=thing} in array {json:t=}
r skyhigh173JSON_json_array_itemH item # of {item:t=thing} in array {json:t=}
r skyhigh173JSON_json_array_reverse reverse array {json:t=}
r skyhigh173JSON_json_array_concat join array {json:t=} and {json2:t=}
-
r skyhigh173JSON_json_vm_getlist get list {list:m=skyhigh173JSON_menu_get_list} as array
c skyhigh173JSON_json_vm_setlist set list {list:m=skyhigh173JSON_menu_get_list} to content {json:t=}
)");
  add("localstorage", "Local Storage", "#0fbd8c", R"(
c localstorage_setProjectId set namespace to {ID:t=project title}
r localstorage_get get key {KEY:t=score}
c localstorage_set set key {KEY:t=score} to {VALUE:t=1000}
c localstorage_remove delete key {KEY:t=score}
r localstorage_getAll get all stored names
c localstorage_removeAll delete storage
r localstorage_keyCount number of keys in storage
r localstorage_itemOfKey key # {NUM:n=1} in storage
)");
  add("files", "Files", "#fcb103", R"(
c files_download download {text:t=Hello, world!} as {file:t=save.txt}
)");
  add("textloader", "Text Loader", "#ff0000", R"(
r textloader_readTextUrl read text from {URL:t=https://}
r textloader_readTextFile read text file {FILE_PATH:t=folder/file.txt} at {BASE_URL:t=https://}
c textloader_prefetch fetch assets early from {BASE_URL:t=} maps {MAPS:t=[]} music {BGM:t=[]} owned {OWNED:t=[]} character lists {LIST:t=} received list {DONE:t=}
)");
  add("fetch", "Fetch", "#0fbd8c", R"(
r fetch_get GET {URL:t=https://extensions.turbowarp.org/hello.txt}
)");
  add("AssetsManager", "Asset Manager", "#57b1ca", R"(
c AssetsManager_addCostume add costume {NAME:t=costume1} from {URL:t=}
c AssetsManager_addSound add sound {NAME:t=sound1} from {URL:t=}
c AssetsManager_addPack add all {KIND:t=모양} in pack {PACK:t=} names {NAMES:t=costumeName} data {URLS:t=costume}
-
c AssetsManager_renameCostume rename costume {COSTUME:m=looks_costume} to {NAME:t=costume1}
c AssetsManager_renameSound rename sound {SOUND:m=sound_sounds_menu} to {NAME:t=sound1}
c AssetsManager_deleteCostume delete costume {COSTUME:m=looks_costume}
c AssetsManager_deleteSound delete sound {SOUND:m=sound_sounds_menu}
-
r AssetsManager_getAllSprites all sprites
r AssetsManager_getAllCostumes all costumes
r AssetsManager_getAllSounds all sounds
r AssetsManager_getCostumeAtIndex name of costume {INDEX:n=1}
r AssetsManager_getSoundAtIndex name of sound {INDEX:n=1}
r AssetsManager_getCostumeData [ATTRIBUTE:index|data URI=dataURI|format|header|asset ID] of {COSTUME:m=looks_costume}
r AssetsManager_getSoundData [ATTRIBUTE:index|data URI=dataURI|format|header|asset ID] of {SOUND:m=sound_sounds_menu}
)");
  add("rngdepth", "Character Layers", "#4a6fa5", R"(
!c rngdepth_sort sort all characters by their y position
!c rngdepth_join put this character just above the others
)");
  add("rng", "RNG", "#4a6fa5", R"(
c rng_tintSprite set tint of {TARGET:m=rng_menu_TARGETS} to {COLOR:c=#ff8080}
-
r rng_readTextFile read text file {FILE_PATH:t=folder/file.txt} at {BASE_URL:t=https://}
r rng_readTextUrl read text from {URL:t=https://}
c rng_prefetch fetch assets early from {BASE_URL:t=} maps {MAPS:t=[]} music {BGM:t=[]} owned {OWNED:t=[]} character lists {LIST:t=} received list {DONE:t=}
-
c rng_mapSharpen keep costumes starting with {PREFIX:t=map} sharp
c rng_mapExact keep costumes starting with {PREFIX:t=detail} sharp at screen size
r rng_mapPixels million pixels of sharp costumes
-
!c rng_depthSort sort all characters by their y position
!c rng_depthJoin put this character just above the others
-
h rng_whenKey when [KEY:F1|F2|F3|F4|F6|F7|F8|F9|F10] key pressed
c rng_setFPS draw {FPS:m=rng_menu_fps} times a second at the same game speed
c rng_drawOnly run this script only when drawing
r rng_getFPS drawings per second
)");
  for (auto m : std::initializer_list<MenuSpec>{
           {"rng_menu_TARGETS", "TARGETS", "$clones", "rng"},
           {"rng_menu_fps", "fps", "60|30|20", "rng"},
           {"text_menu_twAnimate", "twAnimate", "type|rainbow|zoom|shake", "text"},
           {"text_menu_twAlign", "twAlign", "left|center|right", "text"},
           {"text_menu_twFont", "twFont", fonts, "text"},
           {"xeltallivclipblend_menu_props", "props", "width|height|min x|min y|max x|max y", "xeltallivclipblend"},
           {"xeltallivclipblend_menu_blends2", "blends2", "default|default behind|additive|additive with alpha|subtract|subtract with alpha|multiply|invert|mask|erase", "xeltallivclipblend"},
           {"SPtintOnly_menu_TARGETS", "TARGETS", "$clones", "SPtintOnly"},
           {"spritevfx_menu_effect", "effect",
            "blur|motion blur=motionBlur|glow|outline|chromatic aberration=chromatic|wave|ripple|heat haze=heat|glitch|scroll x=scrollX|scroll y=scrollY|"
            "saturation|contrast|invert|posterize|tint|noise|dissolve|polar coordinates=polar|fluid|gradient map=gradientMap|ring mask=ringMask|"
            "brush strokes=brush|directional lighting=lighting|rim lighting=rimLight|brightness=vfxBrightness", "spritevfx"},
           {"spritevfx_menu_colorType", "colorType",
            "glow|outline|tint|dissolve edge=dissolveEdge|gradient dark=gradientDark|gradient middle=gradientMid|gradient bright=gradientBright|lighting=light|rim light=rimLight", "spritevfx"},
           {"spritevfx_menu_param", "param",
            "glow size=glowSize|motion blur direction=motionAngle|wave frequency=waveFrequency|animation speed=speed|dissolve grain=dissolveGrain|spiral|"
            "flow speed x=flowX|flow speed y=flowY|fluid scale=fluidScale|hole size=holeSize|mask softness=maskSoftness|mask tail=maskTail|"
            "brush stroke length=brushStretch|gradient steps=gradientSteps|light angle=lightAngle|light falloff=lightFalloff|rim width=rimSize", "spritevfx"},
           {"spritevfx_menu_gradientSource", "gradientSource", "brightness=luminance|horizontal=x|vertical=y", "spritevfx"},
           {"skyhigh173JSON_menu_types", "types", "Object|Array", "skyhigh173JSON"},
           {"skyhigh173JSON_menu_get_all", "get_all", "keys|values|datas", "skyhigh173JSON"},
           {"skyhigh173JSON_menu_get_list", "get_list", "$lists", "skyhigh173JSON"}})
    defineMenu(m);
}
