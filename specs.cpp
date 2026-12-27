#include "specs.h"
#include "lang.h"

static void localize(BlockSpec &s);
namespace {
QHash<QString, BlockSpec *> specs;
QHash<QString, MenuSpec> menus;
QVector<Category *> order;
QHash<QString, Category *> byId;
QString theme = "three";

const char *motionLines = R"(
!c motion_movesteps move {STEPS:n=10} steps
!c motion_turnright turn @cw {DEGREES:n=15} degrees
!c motion_turnleft turn @ccw {DEGREES:n=15} degrees
-
!c motion_goto go to {TO:m=motion_goto_menu}
!c motion_gotoxy go to x: {X:n=0} y: {Y:n=0}
!c motion_glideto glide {SECS:n=1} secs to {TO:m=motion_glideto_menu}
!c motion_glidesecstoxy glide {SECS:n=1} secs to x: {X:n=0} y: {Y:n=0}
-
!c motion_pointindirection point in direction {DIRECTION:a=90}
!c motion_pointtowards point towards {TOWARDS:m=motion_pointtowards_menu}
-
!c motion_changexby change x by {DX:n=10}
!c motion_setx set x to {X:n=0}
!c motion_changeyby change y by {DY:n=10}
!c motion_sety set y to {Y:n=0}
-
!c motion_ifonedgebounce if on edge, bounce
-
!c motion_setrotationstyle set rotation style [STYLE:left-right|don't rotate|all around]
-
!*r motion_xposition x position
!*r motion_yposition y position
!*r motion_direction direction
.c motion_scroll_right scroll right {DISTANCE:n=10}
.c motion_scroll_up scroll up {DISTANCE:n=10}
.c motion_align_scene align scene [ALIGNMENT:bottom-left|bottom-right|middle|top-left|top-right]
.r motion_xscroll x scroll
.r motion_yscroll y scroll
)";
const char *looksLines = R"(
!c looks_sayforsecs say {MESSAGE:t=Hello!} for {SECS:n=2} seconds
!c looks_say say {MESSAGE:t=Hello!}
!c looks_thinkforsecs think {MESSAGE:t=Hmm...} for {SECS:n=2} seconds
!c looks_think think {MESSAGE:t=Hmm...}
-
!c looks_switchcostumeto switch costume to {COSTUME:m=looks_costume}
!c looks_nextcostume next costume
c looks_switchbackdropto switch backdrop to {BACKDROP:m=looks_backdrops}
^c looks_switchbackdroptoandwait switch backdrop to {BACKDROP:m=looks_backdrops} and wait
c looks_nextbackdrop next backdrop
-
!c looks_changesizeby change size by {CHANGE:n=10}
!c looks_setsizeto set size to {SIZE:n=100} %
-
c looks_changeeffectby change [EFFECT:color=COLOR|fisheye=FISHEYE|whirl=WHIRL|pixelate=PIXELATE|mosaic=MOSAIC|brightness=BRIGHTNESS|ghost=GHOST] effect by {CHANGE:n=25}
c looks_seteffectto set [EFFECT:color=COLOR|fisheye=FISHEYE|whirl=WHIRL|pixelate=PIXELATE|mosaic=MOSAIC|brightness=BRIGHTNESS|ghost=GHOST] effect to {VALUE:n=0}
c looks_cleargraphiceffects clear graphic effects
-
!c looks_show show
!c looks_hide hide
-
!c looks_gotofrontback go to [FRONT_BACK:front|back] layer
!c looks_goforwardbackwardlayers go [FORWARD_BACKWARD:forward|backward] {NUM:i=1} layers
-
!*r looks_costumenumbername costume [NUMBER_NAME:number|name]
*r looks_backdropnumbername backdrop [NUMBER_NAME:number|name]
!*r looks_size size
.c looks_hideallsprites hide all sprites
.c looks_changestretchby change stretch by {CHANGE:n=10}
.c looks_setstretchto set stretch to {STRETCH:n=100} %
#Stretch
!c stretch_setStretch set stretch to x: {X:n=100} y: {Y:n=100}
!c stretch_changeStretch change stretch by x: {DX:n=0} y: {DY:n=0}
-
!c stretch_setStretchX set stretch x to {X:n=100}
!c stretch_setStretchY set stretch y to {Y:n=100}
!c stretch_changeStretchX change stretch x by {DX:n=10}
!c stretch_changeStretchY change stretch y by {DY:n=10}
-
!r stretch_getX x stretch
!r stretch_getY y stretch
)";
const char *soundLines = R"(
c sound_playuntildone play sound {SOUND_MENU:m=sound_sounds_menu} until done
c sound_play start sound {SOUND_MENU:m=sound_sounds_menu}
c sound_stopallsounds stop all sounds
-
c sound_changeeffectby change [EFFECT:pitch=PITCH|pan left/right=PAN] effect by {VALUE:n=10}
c sound_seteffectto set [EFFECT:pitch=PITCH|pan left/right=PAN] effect to {VALUE:n=100}
c sound_cleareffects clear sound effects
-
c sound_changevolumeby change volume by {VOLUME:n=-10}
c sound_setvolumeto set volume to {VOLUME:n=100} %
*r sound_volume volume
)";
const char *eventLines = R"(
h event_whenflagclicked when @flag clicked
h event_whenkeypressed when [KEY_OPTION:$keys] key pressed
!h event_whenthisspriteclicked when this sprite clicked
^h event_whenstageclicked when stage clicked
h event_whenbackdropswitchesto when backdrop switches to [BACKDROP:$backdropnames]
-
h event_whengreaterthan when [WHENGREATERTHANMENU:loudness=LOUDNESS|timer=TIMER] > {VALUE:n=10}
-
h event_whenbroadcastreceived when I receive [BROADCAST_OPTION:$broadcasts]
c event_broadcast broadcast {BROADCAST_INPUT:B}
c event_broadcastandwait broadcast {BROADCAST_INPUT:B} and wait
.h event_whentouchingobject when this sprite touches {TOUCHINGOBJECTMENU:m=event_touchingobjectmenu}
)";
const char *controlLines = R"(
c control_wait wait {DURATION:p=1} seconds
-
c control_repeat repeat {TIMES:w=10} {SUBSTACK:s} @repeat
e control_forever forever {SUBSTACK:s} @repeat
-
c control_if if {CONDITION:b} then {SUBSTACK:s}
c control_if_else if {CONDITION:b} then {SUBSTACK:s} else {SUBSTACK2:s}
c control_wait_until wait until {CONDITION:b}
c control_repeat_until repeat until {CONDITION:b} {SUBSTACK:s} @repeat
c control_while while {CONDITION:b} {SUBSTACK:s} @repeat
-
e control_stop stop [STOP_OPTION:all|this script|other scripts in sprite]
-
!h control_start_as_clone when I start as a clone
c control_create_clone_of create clone of {CLONE_OPTION:m=control_create_clone_of_menu}
!e control_delete_this_clone delete this clone
.c control_for_each for each [VARIABLE:$vars] in {VALUE:w=10} {SUBSTACK:s}
.c control_all_at_once all at once {SUBSTACK:s}
.r control_get_counter counter
.c control_incr_counter increment counter
.c control_clear_counter clear counter
#Clones+
!h lmsclonesplus_whenCloneStartsWithVar when I start as a clone with [INPUTA:$localvars] set to {INPUTB:t=1}
!c lmsclonesplus_createCloneOfMyselfWithVar create clone of myself with [INPUTA:$localvars] set to {INPUTB:t=1}
!c lmsclonesplus_createCloneWithVar create clone of original with [INPUTA:$localvars] set to {INPUTB:t=1}
-
!b lmsclonesplus_touchingCloneWithVar touching clone with [INPUTA:$localvars] set to {INPUTB:t=1} ?
!b lmsclonesplus_touchingMainSprite touching main sprite?
-
!c lmsclonesplus_setVariableOfClone set variable [INPUTA:$localvars] to {INPUTB:t=0} for clones with [INPUTC:$localvars] set to {INPUTD:t=1}
!r lmsclonesplus_getVariableOfClone variable [INPUTA:$localvars] of clone with [INPUTB:$localvars] set to {INPUTC:t=1}
!c lmsclonesplus_setVariableOfMainSprite set variable [INPUTA:$localvars] to {INPUTB:t=1} for main sprite
!r lmsclonesplus_getVariableOfMainSprite variable [INPUT:$localvars] of main sprite
-
!b lmsclonesplus_cloneExists clone with [INPUTA:$localvars] set to {INPUTB:t=1} exists?
!r lmsclonesplus_getThingOfClone [INPUTA:x position|y position|direction|costume #=costume num|costume name|size|volume] of clone with [INPUTB:$localvars] set to {INPUTC:t=1}
!r lmsclonesplus_getThingOfMainSprite [INPUT:x position|y position|direction|costume #=costume num|costume name|size|volume] of main sprite
-
c lmsclonesplus_stopScriptsInSprite stop scripts in {INPUT:m=lmsclonesplus_menu_spriteMenu}
!c lmsclonesplus_stopScriptsInClone stop scripts in clones with [INPUTA:$localvars] set to {INPUTB:t=1}
!c lmsclonesplus_stopScriptsInMainSprite stop scripts in main sprite
-
c lmsclonesplus_deleteClonesInSprite delete clones in {INPUT:m=lmsclonesplus_menu_spriteMenu}
!c lmsclonesplus_deleteCloneWithVar delete clones with [INPUTA:$localvars] set to {INPUTB:t=1}
-
!b lmsclonesplus_isClone is clone?
*r lmsclonesplus_cloneCount clone count
r lmsclonesplus_spriteCloneCount clone count of {INPUT:m=lmsclonesplus_menu_spriteMenu}
)";
const char *sensingLines = R"(
!b sensing_touchingobject touching {TOUCHINGOBJECTMENU:m=sensing_touchingobjectmenu} ?
!b sensing_touchingcolor touching color {COLOR:c=#4c97ff} ?
!b sensing_coloristouchingcolor color {COLOR:c=#ff6680} is touching {COLOR2:c=#ffbf00} ?
!r sensing_distanceto distance to {DISTANCETOMENU:m=sensing_distancetomenu}
-
c sensing_askandwait ask {QUESTION:t=What's your name?} and wait
*r sensing_answer answer
-
b sensing_keypressed key {KEY_OPTION:m=sensing_keyoptions} pressed?
b sensing_mousedown mouse down?
r sensing_mousex mouse x
r sensing_mousey mouse y
-
!c sensing_setdragmode set drag mode [DRAG_MODE:draggable|not draggable]
-
*r sensing_loudness loudness
-
*r sensing_timer timer
c sensing_resettimer reset timer
-
r sensing_of [PROPERTY:$properties] of {OBJECT:m=sensing_of_object_menu}
-
*r sensing_current current [CURRENTMENU:year=YEAR|month=MONTH|date=DATE|day of week=DAYOFWEEK|hour=HOUR|minute=MINUTE|second=SECOND]
r sensing_dayssince2000 days since 2000
-
b sensing_online online?
*r sensing_username username
.b sensing_loud loud?
.r sensing_userid user id
)";
const char *operatorLines = R"(
r operator_add {NUM1:n=} + {NUM2:n=}
r operator_subtract {NUM1:n=} - {NUM2:n=}
r operator_multiply {NUM1:n=} * {NUM2:n=}
r operator_divide {NUM1:n=} / {NUM2:n=}
-
r operator_random pick random {FROM:n=1} to {TO:n=10}
-
b operator_gt {OPERAND1:t=} > {OPERAND2:t=50}
b operator_lt {OPERAND1:t=} < {OPERAND2:t=50}
b operator_equals {OPERAND1:t=} = {OPERAND2:t=50}
-
b operator_and {OPERAND1:b} and {OPERAND2:b}
b operator_or {OPERAND1:b} or {OPERAND2:b}
b operator_not not {OPERAND:b}
-
r operator_join join {STRING1:t=apple } {STRING2:t=banana}
r operator_letter_of letter {LETTER:w=1} of {STRING:t=apple}
r operator_length length of {STRING:t=apple}
b operator_contains {STRING1:t=apple} contains {STRING2:t=a} ?
-
r operator_mod {NUM1:n=} mod {NUM2:n=}
r operator_round round {NUM:n=}
-
r operator_mathop [OPERATOR:abs|floor|ceiling|sqrt|sin|cos|tan|asin|acos|atan|ln|log|e ^|10 ^] of {NUM:n=}
)";
const char *mathLines = R"(#Math
r truefantommath_exponent_block {A:n=} ^ {B:n=}
r truefantommath_root_block {A:n=} √ {B:n=}
r truefantommath_negative_block - {A:n=}
-
b truefantommath_more_or_equal_block {A:t=} ≥ {B:t=50}
b truefantommath_less_or_equal_block {A:t=} ≤ {B:t=50}
b truefantommath_not_equal_block {A:t=} ≠ {B:t=50}
b truefantommath_exactly_equal_block {A:t=} ≡ {B:t=50}
b truefantommath_not_exactly_equal_block {A:t=} ≢ {B:t=50}
b truefantommath_almost_equal_block {A:t=} ≈ {B:t=50}
b truefantommath_not_almost_equal_block {A:t=} ≉ {B:t=50}
b truefantommath_between_or_equal {A:t=0} ≤ {B:t=50} ≤ {C:t=100}
b truefantommath_between {A:t=0} < {B:t=50} < {C:t=100}
-
b truefantommath_nand_block {A:b} nand {B:b}
b truefantommath_nor_block {A:b} nor {B:b}
b truefantommath_xor_block {A:b} xor {B:b}
b truefantommath_xnor_block {A:b} xnor {B:b}
b truefantommath_exactly_cont_block {A:t=apple} exactly contains {B:t=a} ?
-
r truefantommath_sign_of sign of {A:n=0.1}
r truefantommath_clamp_block clamp {A:n=} between {B:n=0} and {C:n=100}
r truefantommath_scale_block map {A:n=} from range {m1:n=0} - {M1:n=100} to range {m2:n=0} - {M2:n=1}
r truefantommath_trunc2_block trunc of {A:n=} with {B:n=1} digits after dot
r truefantommath_trunc_block trunc of {A:n=}
r truefantommath_log_with_base_block log of {A:n=} with base {B:n=10}
r truefantommath_true_math_op true {OPERATOR:m=truefantommath_menu_OPERATOR} {NUM:n=}
r truefantommath_pi_block 𝜋
r truefantommath_e_block 𝘦
r truefantommath_infinity_block ∞
-
b truefantommath_is_multiple_of_block {A:n=} is multiple of {B:n=} ?
b truefantommath_is_number_block is number {A:t=} ?
b truefantommath_is_int_block is int {A:t=} ?
b truefantommath_is_float_block is float {A:t=} ?
b truefantommath_is_safe_number_block is safe number {A:t=} ?
)";
const char *dataLines = R"(
.r data_variable [VARIABLE:$vars]
c data_setvariableto set [VARIABLE:$vars] to {VALUE:t=0}
c data_changevariableby change [VARIABLE:$vars] by {VALUE:n=1}
c data_showvariable show variable [VARIABLE:$vars]
c data_hidevariable hide variable [VARIABLE:$vars]
#Temporary Variables
c lmsTempVars2_setThreadVariable set thread var {VAR:t=variable} to {STRING:t=0}
c lmsTempVars2_changeThreadVariable change thread var {VAR:t=variable} by {NUM:n=1}
r lmsTempVars2_getThreadVariable thread var {VAR:t=variable}
b lmsTempVars2_threadVariableExists thread var {VAR:t=variable} exists?
c lmsTempVars2_forEachThreadVariable for {VAR:t=variable} in {NUM:n=10} {SUBSTACK:s} @repeat
r lmsTempVars2_listThreadVariables active thread variables
-
c lmsTempVars2_setRuntimeVariable set runtime var {VAR:t=variable} to {STRING:t=0}
c lmsTempVars2_changeRuntimeVariable change runtime var {VAR:t=variable} by {NUM:n=1}
r lmsTempVars2_getRuntimeVariable runtime var {VAR:t=variable}
b lmsTempVars2_runtimeVariableExists runtime var {VAR:t=variable} exists?
c lmsTempVars2_deleteRuntimeVariable delete runtime var {VAR:t=variable}
c lmsTempVars2_deleteAllRuntimeVariables delete all runtime variables
r lmsTempVars2_listRuntimeVariables active runtime variables
)";
const char *listLines = R"(
.r data_listcontents [LIST:$lists]
c data_addtolist add {ITEM:t=thing} to [LIST:$lists]
-
c data_deleteoflist delete {INDEX:i=1} of [LIST:$lists]
c data_deletealloflist delete all of [LIST:$lists]
c data_insertatlist insert {ITEM:t=thing} at {INDEX:i=1} of [LIST:$lists]
c data_replaceitemoflist replace item {INDEX:i=1} of [LIST:$lists] with {ITEM:t=thing}
-
r data_itemoflist item {INDEX:i=1} of [LIST:$lists]
r data_itemnumoflist item # of {ITEM:t=thing} in [LIST:$lists]
r data_lengthoflist length of [LIST:$lists]
b data_listcontainsitem [LIST:$lists] contains {ITEM:t=thing} ?
-
c data_showlist show list [LIST:$lists]
c data_hidelist hide list [LIST:$lists]
)";
const char *tableLines = R"(
.r table_contents [TABLE:$tables]
c table_foreach for each [VARIABLE:$vars] in [PART:rows|columns] of [TABLE:$tables] {SUBSTACK:s}
-
c table_set set row {ROW:i=1} column {COLUMN:i=1} of [TABLE:$tables] to {VALUE:t=thing}
c table_change change row {ROW:i=1} column {COLUMN:i=1} of [TABLE:$tables] by {VALUE:n=1}
r table_get row {ROW:i=1} column {COLUMN:i=1} of [TABLE:$tables]
-
c table_addrow add row to [TABLE:$tables]
c table_addcolumn add column to [TABLE:$tables]
c table_insertrow insert row at {ROW:i=1} of [TABLE:$tables]
c table_insertcolumn insert column at {COLUMN:i=1} of [TABLE:$tables]
c table_deleterow delete row {ROW:i=1} of [TABLE:$tables]
c table_deletecolumn delete column {COLUMN:i=1} of [TABLE:$tables]
c table_resize set size of [TABLE:$tables] to {ROWS:w=3} rows and {COLUMNS:w=3} columns
c table_fill fill [TABLE:$tables] with {VALUE:t=0}
c table_sort sort [TABLE:$tables] by column {COLUMN:i=1} [ORDER:ascending|descending]
c table_arrange [HOW:reverse|shuffle] rows of [TABLE:$tables]
c table_swaprows swap rows {ROW:i=1} and {OTHER:i=2} of [TABLE:$tables]
c table_replace replace all {VALUE:t=thing} in [TABLE:$tables] with {NEW:t=0}
c table_clear delete all of [TABLE:$tables]
c table_copy copy [FROM:$tables] to [TABLE:$tables]
-
r table_rows rows of [TABLE:$tables]
r table_columns columns of [TABLE:$tables]
r table_find row # of {VALUE:t=thing} in column {COLUMN:i=1} of [TABLE:$tables]
b table_contains [TABLE:$tables] contains {VALUE:t=thing} ?
r table_count number of {VALUE:t=thing} in [TABLE:$tables]
r table_header column # named {NAME:t=name} in [TABLE:$tables]
r table_lookup {NAME:t=name} of row {ROW:i=2} of [TABLE:$tables]
r table_math [HOW:sum|average|smallest|largest] of column {COLUMN:i=1} of [TABLE:$tables]
b table_empty [TABLE:$tables] is empty?
-
c table_rowtolist copy row {ROW:i=1} of [TABLE:$tables] to [LIST:$lists]
c table_listtorow set row {ROW:i=1} of [TABLE:$tables] to [LIST:$lists]
c table_columntolist copy column {COLUMN:i=1} of [TABLE:$tables] to [LIST:$lists]
c table_listtocolumn set column {COLUMN:i=1} of [TABLE:$tables] to [LIST:$lists]
r table_text [TABLE:$tables] as [FORMAT:CSV|JSON]
c table_load set [TABLE:$tables] from text {TEXT:t=1,2}
-
c table_show show table [TABLE:$tables]
c table_hide hide table [TABLE:$tables]
)";
const char *moreLines = R"(
e procedures_return return {VALUE:t=1}
.r argument_reporter_string_number [VALUE:]
.b argument_reporter_boolean [VALUE:]
)";
const char *penLines = R"(
c pen_clear erase all
!c pen_stamp stamp
!c pen_penDown pen down
!c pen_penUp pen up
!c pen_setPenColorToColor set pen color to {COLOR:c=#0fbd8c}
!c pen_changePenColorParamBy change pen {COLOR_PARAM:m=pen_menu_colorParam} by {VALUE:n=10}
!c pen_setPenColorParamTo set pen {COLOR_PARAM:m=pen_menu_colorParam} to {VALUE:n=50}
!c pen_changePenSizeBy change pen size by {SIZE:n=1}
!c pen_setPenSizeTo set pen size to {SIZE:n=1}
.c pen_setPenShadeToNumber set pen shade to {SHADE:n=1}
.c pen_changePenShadeBy change pen shade by {SHADE:n=1}
.c pen_setPenHueToNumber set pen color to {HUE:n=1}
.c pen_changePenHueBy change pen color by {HUE:n=1}
)";
const char *musicLines = R"(
c music_playDrumForBeats play drum {DRUM:m=music_menu_DRUM} for {BEATS:n=0.25} beats
c music_restForBeats rest for {BEATS:n=0.25} beats
c music_playNoteForBeats play note {NOTE:m=note} for {BEATS:n=0.25} beats
c music_setInstrument set instrument to {INSTRUMENT:m=music_menu_INSTRUMENT}
-
c music_setTempo set tempo to {TEMPO:n=60}
c music_changeTempo change tempo by {TEMPO:n=20}
*r music_getTempo tempo
)";
const char *speechLines = R"(
c text2speech_speakAndWaitBlock speak {WORDS:t=hello}
c text2speech_setVoiceBlock set voice to {VOICE:m=text2speech_menu_voices}
c text2speech_setLanguageBlock set language to {LANGUAGE:m=text2speech_menu_languages}
)";
const char *makeyLines = R"(
h makeymakey_whenMakeyKeyPressed when {KEY:m=makeymakey_menu_KEY} key pressed
h makeymakey_whenCodePressed when {SEQUENCE:m=makeymakey_menu_SEQUENCE} pressed in order
)";

const char *twLines = R"(
r tw_getLastKeyPressed last key pressed
b tw_getButtonIsDown {MOUSE_BUTTON:m=tw_menu_mouseButton} mouse button down?
)";

BlockSpec *parseLine(const QString &line, const QString &category) {
  auto s = new BlockSpec;
  s->category = category;
  int i = 0;
  for (;; ++i) {
    auto c = line[i];
    if (c == '!')
      s->spriteOnly = true;
    else if (c == '^')
      s->stageOnly = true;
    else if (c == '*')
      s->monitor = true;
    else if (c == '.')
      s->hidden = true;
    else
      break;
  }
  switch (line[i].toLatin1()) {
  case 'h': s->shape = Shape::Hat; break;
  case 'e': s->shape = Shape::Cap; break;
  case 'r': s->shape = Shape::Reporter; break;
  case 'b': s->shape = Shape::Boolean; break;
  }
  i += 2;
  int end = line.indexOf(' ', i);
  s->op = line.mid(i, end < 0 ? -1 : end - i);
  auto text = end < 0 ? QString() : line.mid(end + 1);
  QString label;
  auto flush = [&] {
    if (!label.trimmed().isEmpty()) {
      Part p;
      p.text = label.trimmed();
      s->parts << p;
    }
    label.clear();
  };
  for (int k = 0; k < text.size(); ++k) {
    auto c = text[k];
    if (c == '{' || c == '[') {
      int close = text.indexOf(c == '{' ? '}' : ']', k);
      auto body = text.mid(k + 1, close - k - 1);
      flush();
      Part p;
      p.name = body.section(':', 0, 0);
      auto rest = body.section(':', 1);
      if (c == '[') {
        p.kind = Part::Field;
        p.options = rest;
        if (!rest.startsWith('$'))
          p.value = splitOptions(rest).value(0).second;
      } else {
        auto type = rest.left(1);
        auto def = rest.mid(2);
        if (type == "b")
          p.kind = Part::Bool;
        else if (type == "s")
          p.kind = Part::Stmt;
        else {
          p.kind = Part::Input;
          if (type == "m")
            p.menu = def;
          else {
            static const QString types = "npwiactB";
            p.literal = int(types.indexOf(type)) + 4;
            p.value = def;
          }
        }
      }
      s->parts << p;
      k = close;
    } else if (c == '@' && k + 1 < text.size() && text[k + 1].isLetter()) {
      flush();
      int stop = k + 1;
      while (stop < text.size() && text[stop].isLetterOrNumber())
        ++stop;
      Part p;
      p.kind = Part::Icon;
      p.text = text.mid(k + 1, stop - k - 1);
      if (p.text == "repeat")
        s->loop = true;
      else
        s->parts << p;
      k = stop - 1;
    } else
      label += c;
  }
  flush();
  return s;
}
void setup() {
  static bool done = false;
  if (done)
    return;
  done = true;
  auto add = [](const char *id, const char *name, const char *color,
                const char *lines, bool ext = false) {
    defineCategory(id, name, QColor(color), lines, ext);
  };
  add("motion", "Motion", "#4c97ff", motionLines);
  add("looks", "Looks", "#9966ff", looksLines);
  add("sound", "Sound", "#cf63cf", soundLines);
  add("event", "Events", "#ffbf00", eventLines);
  add("control", "Control", "#ffab19", controlLines);
  add("sensing", "Sensing", "#5cb1d6", sensingLines);
  add("operator", "Operators", "#59c059", (QByteArray(operatorLines) + mathLines).constData());
  add("data", "Variables", "#ff8c1a", dataLines);
  add("list", "Lists", "#ff661a", listLines);
  add("table", "Tables", "#0fa3a3", tableLines);
  add("vectortools", "Vector Optimizer", "#5b6ee1", "");
  add("procedures", "My Blocks", "#ff6680", moreLines);
  add("pen", "Pen", "#0fbd8c", penLines, true);
  add("music", "Music", "#0fbd8c", musicLines, true);
  add("text2speech", "Text to Speech", "#0fbd8c", speechLines, true);
  add("makeymakey", "Makey Makey", "#0fbd8c", makeyLines, true);
  add("tw", "TurboWarp Blocks", "#ff4c4c", twLines, true);
  for (auto m : std::initializer_list<MenuSpec>{
           {"motion_goto_menu", "TO", "$goto", "motion"},
           {"motion_glideto_menu", "TO", "$goto", "motion"},
           {"motion_pointtowards_menu", "TOWARDS", "$towards", "motion"},
           {"looks_costume", "COSTUME", "$costumes", "looks"},
           {"looks_backdrops", "BACKDROP", "$backdrops", "looks"},
           {"sound_sounds_menu", "SOUND_MENU", "$sounds", "sound"},
           {"event_touchingobjectmenu", "TOUCHINGOBJECTMENU", "$touching",
            "event"},
           {"control_create_clone_of_menu", "CLONE_OPTION", "$clones",
            "control"},
           {"lmsclonesplus_menu_spriteMenu", "spriteMenu", "$sprites", "control"},
           {"truefantommath_menu_OPERATOR", "OPERATOR", "sin|cos|tan|asin|acos|atan", "operator"},
           {"sensing_touchingobjectmenu", "TOUCHINGOBJECTMENU", "$touching",
            "sensing"},
           {"sensing_distancetomenu", "DISTANCETOMENU", "$distance", "sensing"},
           {"sensing_keyoptions", "KEY_OPTION", "$keys", "sensing"},
           {"sensing_of_object_menu", "OBJECT", "$objects", "sensing"},
           {"pen_menu_colorParam", "colorParam",
            "color|saturation|brightness|transparency", "pen"},
           {"music_menu_DRUM", "DRUM",
            "(1) Snare Drum=1|(2) Bass Drum=2|(3) Side Stick=3|(4) Crash "
            "Cymbal=4|(5) Open Hi-Hat=5|(6) Closed Hi-Hat=6|(7) "
            "Tambourine=7|(8) Hand Clap=8|(9) Claves=9|(10) Wood Block=10|(11) "
            "Cowbell=11|(12) Triangle=12|(13) Bongo=13|(14) Conga=14|(15) "
            "Cabasa=15|(16) Guiro=16|(17) Vibraslap=17|(18) Cuica=18",
            "music"},
           {"music_menu_INSTRUMENT", "INSTRUMENT",
            "(1) Piano=1|(2) Electric Piano=2|(3) Organ=3|(4) Guitar=4|(5) "
            "Electric Guitar=5|(6) Bass=6|(7) Pizzicato=7|(8) Cello=8|(9) "
            "Trombone=9|(10) Clarinet=10|(11) Saxophone=11|(12) Flute=12|(13) "
            "Wooden Flute=13|(14) Bassoon=14|(15) Choir=15|(16) "
            "Vibraphone=16|(17) Music Box=17|(18) Steel Drum=18|(19) "
            "Marimba=19|(20) Synth Lead=20|(21) Synth Pad=21",
            "music"},
           {"note", "NOTE", "$note", "music"},
           {"text2speech_menu_voices", "voices",
            "alto=ALTO|tenor=TENOR|squeak=SQUEAK|giant=GIANT|kitten=KITTEN",
            "text2speech"},
           {"text2speech_menu_languages", "languages",
            "English=en|French=fr|German=de|Italian=it|Japanese=ja|Korean=ko|"
            "Polish=pl|Portuguese=pt|Russian=ru|Spanish=es|Turkish=tr",
            "text2speech"},
           {"makeymakey_menu_KEY", "KEY",
            "space=SPACE|up arrow=UP|down arrow=DOWN|right arrow=RIGHT|left "
            "arrow=LEFT|w=w|a=a|s=s|d=d|f=f|g=g",
            "makeymakey"},
           {"makeymakey_menu_SEQUENCE", "SEQUENCE",
            "left up right=LEFT UP RIGHT|right up left=RIGHT UP LEFT|left "
            "right=LEFT RIGHT|right left=RIGHT LEFT|up down=UP DOWN|down "
            "up=DOWN UP|up right down left=UP RIGHT DOWN LEFT|space space "
            "space=SPACE SPACE SPACE",
            "makeymakey"},
           {"tw_menu_mouseButton", "mouseButton",
            "(0) primary=0|(1) middle=1|(2) secondary=2", "tw"}})
    defineMenu(m);
  defineNatives();
}
QColor shade(QColor c, double f) {
  float h, s, l, a;
  c.getHslF(&h, &s, &l, &a);
  return QColor::fromHslF(h, s, float(qBound(0., l * f, 1.)), a);
}
void paint(Category &c, QColor base) {
  static const QHash<QString, QStringList> classic = {
      {"motion", {"#4c97ff", "#4280d7", "#3373cc"}},
      {"looks", {"#9966ff", "#855cd6", "#774dcb"}},
      {"sound", {"#cf63cf", "#c94fc9", "#bd42bd"}},
      {"event", {"#ffbf00", "#e6ac00", "#cc9900"}},
      {"control", {"#ffab19", "#ec9c13", "#cf8b17"}},
      {"sensing", {"#5cb1d6", "#47a8d1", "#2e8eb8"}},
      {"operator", {"#59c059", "#46b946", "#389438"}},
      {"data", {"#ff8c1a", "#ff8000", "#db6e00"}},
      {"list", {"#ff661a", "#ff5500", "#e64d00"}},
      {"table", {"#0fa3a3", "#0d9292", "#0b7c7c"}},
      {"procedures", {"#ff6680", "#ff4d6a", "#ff3355"}},
      {"pen", {"#0fbd8c", "#0da57a", "#0b8e69"}}};
  auto t = classic.value(c.id);
  if (t.isEmpty() && base == QColor("#0fbd8c"))
    t = classic["pen"];
  if (!t.isEmpty()) {
    c.primary = QColor(t[0]);
    c.secondary = QColor(t[1]);
    c.tertiary = QColor(t[2]);
  } else {
    c.primary = base;
    c.secondary = shade(base, .9);
    c.tertiary = shade(base, .8);
  }
  if (theme == "contrast") {
    c.primary = shade(c.primary, 1.18);
    c.secondary = shade(c.primary, 1.12);
    c.tertiary = shade(c.primary, .5);
  } else if (theme == "dark") {
    auto bright = c.primary;
    c.primary = shade(bright, .38);
    c.secondary = shade(bright, .26);
    c.tertiary = bright;
  }
}
QHash<QString, QColor> bases;
} // namespace

void setBlockTheme(const QString &t) {
  setup();
  theme = t;
  for (auto c : std::as_const(order))
    paint(*c, bases[c->id]);
}
void defineCategory(const QString &id, const QString &name, QColor primary,
                    const QString &lines, bool extension) {
  setup();
  removeCategory(id);
  auto c = new Category;
  c->id = id;
  c->name = name;
  c->extension = extension;
  bases[id] = primary;
  paint(*c, primary);
  for (auto line : lines.split('\n')) {
    if (line.isEmpty())
      continue;
    if (line == "-" || line.startsWith('#')) {
      c->palette << line;
      continue;
    }
    auto s = parseLine(line, id);
    specs[s->op] = s;
    localize(*s);
    if (!s->hidden)
      c->palette << s->op;
  }
  order << c;
  byId[id] = c;
}
void removeCategory(const QString &id) {
  // Specs stay allocated because open views may still point at them.
  if (auto c = byId.take(id))
    order.removeAll(c);
}
// Lays the parts of a block out in the order a translated message uses.
static void localize(BlockSpec &s) {
  if (s.english.isEmpty())
    s.english = s.parts;
  auto text = isKorean() ? koreanMessage(s.op) : QString();
  s.parts = s.english;
  if (text.isEmpty())
    return;
  QVector<Part> out;
  auto label = [&](const QString &t) {
    if (t.trimmed().isEmpty())
      return;
    Part p;
    p.text = t.trimmed();
    out << p;
  };
  static const QRegularExpression slot("\\{(\\w+)\\}|@(\\w+)");
  qsizetype last = 0;
  for (auto it = slot.globalMatch(text); it.hasNext();) {
    auto m = it.next();
    label(text.mid(last, m.capturedStart() - last));
    last = m.capturedEnd();
    for (auto &p : std::as_const(s.english))
      if (m.captured(1).isEmpty() ? p.kind == Part::Icon && p.text == m.captured(2)
                                  : p.name == m.captured(1) && p.kind != Part::Label)
        out << p;
  }
  label(text.mid(last));
  s.parts = out;
}
void localizeBlocks() {
  setup();
  for (auto s : std::as_const(specs))
    localize(*s);
}
void defineMenu(const MenuSpec &m) { menus[m.op] = m; }
const QVector<Category *> &categories() {
  setup();
  return order;
}
const Category *findCategory(const QString &id) {
  setup();
  return byId.value(id);
}
const BlockSpec *findSpec(const QString &op) {
  setup();
  return specs.value(op);
}
const MenuSpec *findMenu(const QString &op) {
  setup();
  auto i = menus.constFind(op);
  return i == menus.constEnd() ? nullptr : &*i;
}
const Category &categoryOf(const QString &op) {
  setup();
  static Category unknown{"unknown", "Unknown", QColor("#5f7183"),
                          QColor("#536475"), QColor("#445362"), {}, true};
  QString id;
  if (auto s = specs.value(op))
    id = s->category;
  else if (auto m = findMenu(op))
    id = m->category;
  else
    id = op.section('_', 0, 0);
  if (id == "argument")
    id = "procedures";
  auto c = byId.value(id);
  return c ? *c : unknown;
}
QVector<QPair<QString, QString>> splitOptions(const QString &options) {
  QVector<QPair<QString, QString>> out;
  for (auto &o : options.split('|')) {
    int eq = int(o.lastIndexOf('='));
    out << (eq < 0 ? qMakePair(o, o) : qMakePair(o.left(eq), o.mid(eq + 1)));
  }
  return out;
}
const Part *BlockSpec::part(const QString &name) const {
  for (auto &p : parts)
    if (p.name == name)
      return &p;
  return nullptr;
}
bool BlockSpec::isC() const {
  for (auto &p : parts)
    if (p.kind == Part::Stmt)
      return true;
  return false;
}
Obj instantiate(const BlockSpec &spec, const QString &id, Obj &extra) {
  Obj inputs, fields;
  for (auto &p : spec.parts) {
    if (p.kind == Part::Field)
      fields[p.name] = Arr{p.value, QJsonValue::Null};
    else if (p.kind == Part::Input && !p.menu.isEmpty()) {
      auto m = findMenu(p.menu);
      auto shadow = newId();
      extra[shadow] = Obj{
          {"opcode", p.menu},
          {"inputs", Obj{}},
          {"fields",
           Obj{{m ? m->field : p.name, Arr{p.value, QJsonValue::Null}}}},
          {"shadow", true},
          {"topLevel", false},
          {"next", QJsonValue::Null},
          {"parent", id}};
      inputs[p.name] = Arr{1, shadow};
    } else if (p.kind == Part::Input)
      inputs[p.name] = Arr{1, Arr{p.literal, p.value}};
  }
  Obj b{{"opcode", spec.op},      {"inputs", inputs},
        {"fields", fields},       {"shadow", false},
        {"topLevel", false},      {"next", QJsonValue::Null},
        {"parent", QJsonValue::Null}};
  if (spec.op == "control_stop")
    b["mutation"] =
        Obj{{"tagName", "mutation"}, {"children", Arr{}}, {"hasnext", "false"}};
  return b;
}

ProcInfo ProcInfo::from(const Obj &m) {
  ProcInfo p;
  p.code = m["proccode"].toString();
  auto list = [&](const char *key) {
    QStringList out;
    auto v = m[QLatin1String(key)];
    auto a = v.isArray()
                 ? v.toArray()
                 : QJsonDocument::fromJson(v.toString().toUtf8()).array();
    for (auto i : a)
      out << i.toVariant().toString();
    return out;
  };
  p.ids = list("argumentids");
  p.names = list("argumentnames");
  p.defaults = list("argumentdefaults");
  auto w = m["warp"];
  p.warp = w.isBool() ? w.toBool() : w.toString() == "true";
  return p;
}
Obj ProcInfo::mutation(bool prototype) const {
  auto text = [](const QStringList &l) {
    return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(l))
                                 .toJson(QJsonDocument::Compact));
  };
  Obj m{{"tagName", "mutation"},
        {"children", Arr{}},
        {"proccode", code},
        {"argumentids", text(ids)},
        {"warp", warp ? "true" : "false"}};
  if (prototype) {
    m["argumentnames"] = text(names);
    m["argumentdefaults"] = text(defaults);
  }
  return m;
}
