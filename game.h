#pragma once
// ============================================================
//  game.h —— ⚙️ 后端·规则（游戏「怎么运转」，与画面无关）
// ============================================================
//  拆分后的第 2 个模块，是整个游戏的「大脑」：血量、伤害、索敌、
//  移动、部署、撤退、胜负……全在这。
//
//  【关键约定】后端不画任何东西、不持有任何贴图/窗口。
//    - 它只用到 SFML 的「数据类型」：向量(坐标)、颜色、矩形。
//    - 所以这里 include 的是 <SFML/Graphics/Color.hpp> 这种小头文件，
//      而不是整个 <SFML/Graphics.hpp>。sf::Color 只是 4 个字节的 RGBA 数据，
//      不是贴图。
//    - 画面部分全在 render.h/.cpp；render 认识 game，game 不认识 render
//      （「模型不依赖视图」）。
//
//  类的方法：类里只「声明」，实现放到 game.cpp —— 这就是「分离编译」。
// ============================================================

#include "config.h"
#include <SFML/System/Vector2.hpp>
#include <SFML/Graphics/Color.hpp>   // sf::Color：4 字节 RGBA 数据（不是贴图）
#include <SFML/Graphics/Rect.hpp>    // sf::FloatRect：矩形数据（点击判定 / 按钮几何）
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>


// ---------- 坐标 / 几何：Cell + 运算符重载 ----------
// 给自定义类型写运算符，把满屏的「a.row==b.row && a.col==b.col」、邻格偏移
// 写得像数学一样清爽。这就是「运算符重载」这一课的现实用武之地。
struct Cell {
    int row = 0, col = 0;
};

// ★ 任务1：实现 Cell 的四个运算符（下面是占位桩，故意写错——请替换成正确实现）。
//   有了它们，a==b 表示「同一格」、a+b / a-b 表示坐标的相加 / 相减；
//   移动寻路、点击选中、部署 / 撤退等一大片功能才会「活」过来。
inline bool operator==(Cell a, Cell b) { return false; }   // ★ 任务1：两格是否同一格？（比较 row、col）
inline bool operator!=(Cell a, Cell b) { return true;  }   // ★ 任务1：两格是否不同？（提示：复用 == —— return !(a == b);）
inline Cell operator+ (Cell a, Cell b) { return a; }       // ★ 任务1：坐标相加（走一步 / 取邻格）
inline Cell operator- (Cell a, Cell b) { return a; }       // ★ 任务1：坐标相减（两格之差 = 位移向量）

// 一个位移向量（把 Cell 当向量看）的「长度的平方」= 各分量平方和。免开方、纯整数比大小够用。
// 配合 operator-：两格 a、b 的距离平方 = norm2(a - b)。例：norm2({1,1}) == 2（长度 √2）。
inline int norm2(Cell v) { return v.row * v.row + v.col * v.col; }

// 四个方向的单位偏移：cell + DIR_LEFT 就是左边那格。给寻路用。
const Cell DIR_LEFT{ 0, -1 }, DIR_UP{ -1, 0 }, DIR_DOWN{ 1, 0 }, DIR_RIGHT{ 0, 1 };

// 这个格子在棋盘范围内吗？（寻路取邻格时防越界。）
inline bool inBounds(Cell c) { return c.row >= 0 && c.row < GRID_H && c.col >= 0 && c.col < GRID_W; }

// 格子(行,列) → 该格中心的像素坐标。纯数学，前后端都会用到。
inline sf::Vector2f cellCenter(int row, int col)
{
    return sf::Vector2f((col + 0.5f) * CELL_W, (row + 0.5f) * CELL_H);
}
inline sf::Vector2f cellCenter(Cell c) { return cellCenter(c.row, c.col); }   // Cell 版重载


// ---------- 地图（关卡数据）----------
//   'S' 出怪口   'E' 终点（蓝门）   '#' 怪物路径（也是「地面」：近战/重装可部署）
//   'P' 高台（怪不能走，可放远程：狙击/术师）   '.' 不可走、不可部署
//   全程只读 → 用 const（命名空间 const 是内部链接，放头文件安全、不需 extern）。
const std::vector<std::string> map = {
    "E#########.",
    ".#PPP#####S",
    ".#PPP#####.",
    ".#PP.#####S",
    "E#########.",
};

inline bool isExit(Cell c) { return inBounds(c) && map[c.row][c.col] == 'E'; }   // 到这格 = 漏进蓝门（越界的格不算）

// 到最近蓝门(E)的「直线距离的平方」。地图可能有多个蓝门，取最近那个。
// 只看格子间的直线距离，不管路线。（比远近用平方即可，见上方的 norm2）
// ★ 任务2：实现它——扫地图上所有 'E'，对每个门算 norm2(门格 - c) 得距离平方，留最小的那个。
//           （这里正好用上你在任务1写的 operator-：门格 - c 得到位移向量，再交给 norm2。）
inline int dist2ToNearestExit(Cell c)
{
    return 0;   // ★ 任务2 占位：先恒返回 0（此时巡林者分不出远近）；实现后改成真正的「最近距离平方」。
}

// ---------- 敌人行进路线（手工指定，不再自动寻路）----------
// 每条路线 = 一张与 map 同尺寸的图：R 标出这条路线经过的格，S 是它的起点(出怪口)，E 是终点。
// 上出怪口的怪走 ROUTE_GRID[0]、下出怪口的走 ROUTE_GRID[1]（两条在中间交叉）。换路线只改这里。
const int NUM_ROUTES = 2;
const std::vector<std::string> ROUTE_GRID[NUM_ROUTES] = {
    {   // 路线 0：上方出怪口 → 下方终点
        "E#########.",
        ".#PPPRRRRRS",
        ".#PPPR####.",
        ".#PP.R####S",
        "ERRRRR####.",
    },
    {   // 路线 1：下方出怪口 → 上方终点
        "ERRRRRR###.",
        ".#PPP#R###S",
        ".#PPP#R###.",
        ".#PP.#RRRRS",
        "E#########.",
    },
};

inline char routeChar(int rid, Cell c) { return ROUTE_GRID[rid][c.row][c.col]; }   // 路线图上这格的字符

// 某条路线的起点(出怪口)：路线图里含全部 S，但只有它自己的那个 S 旁边紧挨着 R。
inline Cell routeSpawn(int rid)
{
    for (int r = 0; r < GRID_H; ++r)
        for (int c = 0; c < GRID_W; ++c)
            if (ROUTE_GRID[rid][r][c] == 'S')
                for (Cell d : { DIR_LEFT, DIR_UP, DIR_DOWN, DIR_RIGHT })
                {
                    Cell n = Cell{ r, c } + d;
                    if (inBounds(n) && ROUTE_GRID[rid][n.row][n.col] == 'R') return { r, c };
                }
    return { -1, -1 };   // 该路线没画对（找不到连着 R 的出怪口）
}


// ---------- 战斗属性 + 伤害公式 ----------

// 一个单位的战斗属性。Enemy 和 Operator 各存一份——这只是共享的「数据包」，不是继承。
struct CombatStats {
    int   atk;          // 攻击力
    float interval;     // 攻击间隔（秒）
    int   rangeRadius;  // 攻击范围半径：0=本格1x1, 1=3x3, 2=5x5
    bool  magic;        // 攻击类型：true=法术, false=物理
    int   def;          // 防御力
    float resist;       // 魔法抗性（0..1）
};

// 伤害公式（工具，已给）：物理 = 攻击力 - 目标防御；法术 = 攻击力 ×(1 - 目标法抗)；都不低于攻击力的 5%。（体见 game.cpp）
int computeDamage(const CombatStats& a, const CombatStats& d);


// ---------- 敌人数据表（仿 OP_DEF：一敌一行）----------
// 加敌人只加一行：名字 / 美术文件名 / 血量 / 移速 / 能否被阻挡 / 战斗属性。
const int ENEMY_TYPES = 4;
const int ENEMY_SLUG = 0, ENEMY_SOLDIER = 1, ENEMY_GHOST = 2, ENEMY_SHIELD = 3;

struct EnemyDef {
    const char* name;      // 敌人名（源石虫/士兵/幽灵）——自文档，暂不显示
    const char* asset;     // 美术文件名：graphics/enemy/<asset>.png（前端 loadAssets 用）
    int         maxHp;     // 最大血量
    float       stepTime;  // 每格用时(秒)：越小走得越快
    bool        blockable; // 能否被干员阻挡（幽灵=false，无视阻挡）
    sf::Color   color;     // 缺图兜底色（前端画不出贴图时用）
    CombatStats cs;        // 战斗属性（攻击力/间隔/范围/类型/防御/法抗）
};

// 下标 = 敌人编号 type。
const EnemyDef ENEMY_DEF[ENEMY_TYPES] = {
    { "源石虫", "slug",    550,  1.7f, true,  sf::Color(220,  60,  60), { 130, 1.7f, 0, false,   0, 0.20f } },  // ENEMY_SLUG
    { "士兵",   "soldier", 1650, 2.3f, true,  sf::Color(150, 150, 160), { 200, 2.0f, 0, false, 100, 0.00f } },  // ENEMY_SOLDIER
    { "幽灵",   "ghost",   200,  1.0f, false, sf::Color(185, 220, 230), {   0, 1.0f, 0, false,   0, 0.50f } },  // ENEMY_GHOST（快/无视阻挡/不攻击/法抗50%）
    { "盾兵",   "shield",  5000, 4.0f, true,  sf::Color( 90, 110, 150), { 600, 2.5f, 0, false, 800, 0.10f } },  // ENEMY_SHIELD（肉盾：高血/高防/慢）
};


// ---------- 出兵编排（波次表）----------
// 一组出兵：从 startTime 秒起、在 route 号路线上，按 types 依次放出敌人（组内按各自移速错峰，
// 免得堆在出怪口）。想「上下同时出」＝写两组同 startTime、不同 route。加/改波次只动这张表。
struct SpawnGroup {
    float            startTime;   // 该组第一只出场时间（秒，从开局算）
    int              route;       // 走哪条路线（ROUTE_GRID 下标：0=上口, 1=下口）
    std::vector<int> types;       // 依次放出的敌人类型（ENEMY_*）
};

// 各波出场时间（秒；下面几处「大概/稍晚/进门后」都是估的，playtest 后调这几个数即可）：
const float T_WAVE1 = 0.f;    // 第1波：上路 3 源石虫
const float T_WAVE2 = 7.f;    // 第2波：下路 1虫+2士兵（稍晚）
const float T_WAVE3 = 42.f;   // 第3波：上下各 3 士兵（大概前面敌人清完）
const float T_GHOST1 = 58.f;   // 幽灵：上下各 1（≈士兵走到一半、开始交战时）
const float T_GHOST2 = 62.f;   // 幽灵：上下各 1（≈士兵走到一半、开始交战时）
const float T_WAVE4 = 72.f;   // 第4波：上路 3虫+1盾兵、下路 3士兵（≈幽灵进门后）

const std::vector<SpawnGroup> SCHEDULE = {
    { T_WAVE1, 0, { ENEMY_SLUG,    ENEMY_SLUG,    ENEMY_SLUG } },                    // 上：3 源石虫
    { T_WAVE2, 1, { ENEMY_SLUG,    ENEMY_SOLDIER, ENEMY_SOLDIER } },                // 下：1虫 + 2士兵
    { T_WAVE3, 0, { ENEMY_SOLDIER, ENEMY_SOLDIER, ENEMY_SOLDIER } },                // 上：3士兵
    { T_WAVE3, 1, { ENEMY_SOLDIER, ENEMY_SLUG, ENEMY_SLUG } },                // 下：2虫+1士兵（与上同时）
    { T_GHOST1, 0, { ENEMY_GHOST } },                                               // 上：1幽灵
    { T_GHOST2, 1, { ENEMY_GHOST } },                                               // 下：1幽灵
    { T_WAVE4, 0, { ENEMY_SLUG, ENEMY_SLUG, ENEMY_SLUG, ENEMY_SHIELD } },          // 上：3虫 + 1盾兵
    { T_WAVE4, 1, { ENEMY_SOLDIER, ENEMY_SOLDIER, ENEMY_SOLDIER } },               // 下：3兵
};

// 干员编号（type，= OP_DEF 的下标；按干员名命名）。
const int OP_COUNTS  = 5;   // ★ 任务3 会 +1（新增蕾缪安）
const int OP_RANGERS = 0, OP_NOIRCORNE = 1, OP_DURIN = 2, OP_EYJAFJALLA = 3, OP_YU = 4;   // ★ 任务3 补 OP_LEMUEN = 5

// 职业常量（干员的「职业」；OP_DEF.role 用它，canPlaceHere 也据此定站位）。
const int OP_SNIPER = 0, OP_DEFENDER = 1, OP_CASTER = 2;


// 索敌模式：干员在射程内多个敌人里挑哪一个打。每个干员在 OP_DEF 里选一种（用「枚举 + switch」分派）。
// 加一种索敌 ＝ 加一个枚举值 + 在 findEnemyInRange 的 switch 里加一个 case（各跑一段查找）。任务2、任务3 会各加一种。
enum TargetMode {
    TARGET_FIRST,        // 列表最先（= 默认；一开始所有干员都用它「见谁打谁」）
    // ★ 任务2：在这里加一种「离出口最近」的索敌（巡林者用），例如 TARGET_NEAREST_EXIT。
    // ★ 任务3：在这里加一种「防御最高优先」的索敌（蕾缪安用），例如 TARGET_HIGHEST_DEF。
};

// ---------- 干员数据表 ----------
// 一个干员的核心数据：名字/职业/美术前缀/费用/血量/战斗属性/弹道旋转/阻挡数/索敌。
//   美术全部按名派生：operator/<asset>_fig|_model.png、弹道 effect/<asset>_hit.png；
//   主题色（UI）按【职业】在前端取（见 render.cpp 的 ROLE_COLOR）——数据表里不放任何美术/颜色信息。
struct OperatorDef {
    const char* name;    // 干员名（巡林者/黑角/杜林/艾雅法拉）
    int         role;    // 职业：OP_SNIPER / OP_DEFENDER / OP_CASTER（canPlaceHere 定站位；前端按它取主题色）
    const char* asset;   // 美术前缀：operator/<asset>_fig|_model.png、弹道 effect/<asset>_hit.png（前端全按它派生）
    int         cost;    // 部署费用
    int         maxHp;   // 最大血量
    CombatStats cs;      // 战斗属性（远程 = rangeRadius>0，会发弹）
    bool        spin;    // 弹道是否朝飞行方向旋转（箭矢=true / 法球=false）
    int         block;   // 阻挡数：最多同时挡住几个敌人（干员自己的属性，不由职业推）
    TargetMode  target;  // 索敌模式：射程内挑哪个敌人打
};

// 干员数据表（下标 = 干员编号 type）。role=职业常量（定站位 + 前端取主题色）；spin=弹道旋转；block=阻挡数；target=索敌。
const OperatorDef OP_DEF[OP_COUNTS] = {
    { "巡林者",   OP_SNIPER,   "rangers",    15, 1000, { 200, 1.7f, 2, false,  50, 0.00f }, true,  1, TARGET_FIRST },  // OP_RANGERS（狙击→高台；箭矢转向）——★任务2 会把它的索敌改成「离出口最近」
    { "黑角",     OP_DEFENDER, "noircorne",  10, 2400, { 100, 2.5f, 0, false, 150, 0.00f }, false, 3, TARGET_FIRST },  // OP_NOIRCORNE（重装→地面，挡3，近战无弹道）
    { "杜林",     OP_CASTER,   "durin",      20, 1300, { 150, 2.0f, 1, true,    0, 0.00f }, false, 1, TARGET_FIRST },  // OP_DURIN（术师→高台，法球不转）
    { "艾雅法拉", OP_CASTER,   "eyjafjalla", 22, 1400, { 250, 2.0f, 1, true,    0, 0.20f }, false, 1, TARGET_FIRST },  // OP_EYJAFJALLA（术师→高台，火球不转）
    { "余",       OP_DEFENDER, "yu",         12, 2600, { 150, 2.5f, 0, false, 200, 0.10f }, false, 3, TARGET_FIRST },  // OP_YU（重装→地面，挡3，法抗10%）
    // ★ 任务3：在这里新增干员「蕾缪安」——照上面格式加一行。
    //   （蕾缪安的索敌模式是一种新的打防御最高敌人的模式；美术 lemuen_* 已放好）。别忘了上面 OP_COUNTS 改 6、补 OP_LEMUEN=5。
};


// 一枚飞行中的弹体（纯视觉）：从 from 直线飞到 to，t 到 dur 就消失。
// 后端只负责「记下这一枪从哪飞到哪、是哪种」，怎么画由前端管。
struct Projectile {
    sf::Vector2f from, to;   // 起点(干员) / 终点(开火时目标格中心)
    float t = 0.f;           // 已飞时间
    float dur = 0.15f;       // 总飞行时间 = 距离 / PROJECTILE_SPEED
    int   opType = 0;        // 哪个干员发的（前端据此取 <asset>_hit 贴图 / 职业色 / 是否旋转）
};


// ============================================================
//  class Enemy —— 一个敌人（数据 + 移动逻辑；怎么画在 render.cpp）
// ============================================================
class Enemy {
public:
    Cell  cell;              // 当前所在格（row/col 打包成一个 Cell）
    Cell  prev;              // 上一格（平滑滑行时从这里插值过来；也用来判断寻路的来路）
    int   routeId;           // 走第几条路线（ROUTE_GRID 下标）
    int   type;              // 敌人种类：ENEMY_SLUG / ENEMY_SOLDIER / ENEMY_GHOST
    int   id;                // 稳定编号：堆在同一格时用来左右错开，避免糊在一起
    int   hp;                // 当前血量（实时；被攻击时减少，血条会跟着变）
    int   maxHp;             // 最大血量（来自 ENEMY_DEF，画血条用）
    bool  blockable;         // 能否被干员阻挡（幽灵=false，无视阻挡）
    CombatStats cs;          // 战斗属性（攻击力/间隔/范围/类型/防御/法抗）
    float atkTimer;          // 攻击计时器：攒够 cs.interval 就打一次
    float atkAnim;           // 攻击动画剩余时间（>0 时贴图摇一下）
    bool  alive;             // 是否还在场上
    bool  blocked;           // 本帧是否被干员挡住（用于绘制时下移/错开）
    float stepTime;          // 每格用时(秒)：越小走得越快（移动速度，来自 ENEMY_DEF）
    float step;              // 走格计时器；<0 = 还没进场（错开出场）

    // 每格用时：spawnWaves 排错峰出场时用（实例还没造出来，按 type 查表）。（体见 game.cpp）
    static float stepTimeOf(int t);

    // 构造：从 ENEMY_DEF[t] 取该种敌人的血量/移速/能否被阻挡/战斗属性来初始化（体见 game.cpp）。
    Enemy(Cell start, int rid, int t, int id_, float startDelay);

    bool onField() const;    // 是否已进场（step>=0；<0 = 还在场外排队错峰出场）（体见 cpp）

    // 移动一步（实现见 game.cpp）。blocked=true（同格有干员挡住）时停在原地专心打、不前进。
    // 走到终点 E 返回 true（这只漏进了蓝门）。
    bool update(float dt, bool blocked);

    // —— 一个敌人「对自己做的事」（封装：自己管自己的血量/攻击节奏；体全见 game.cpp）——
    float hpRatio() const;                    // 血条比例 = hp/maxHp（画血条用）
    void  takeDamage(const CombatStats& atk); // 挨一下：按自身防御/法抗算实伤，血空则 alive=false
    bool  attackReady(float dt);              // 衰减出手动画 + 推进攻击计时器；攒够 cs.interval 返回 true
    void  onAttack();                         // 出手了：计时器归零 + 触发贴图摇一下
    void  holdAttack();                       // 没目标：计时器保持就绪，一有目标立刻打
};


// ============================================================
//  class Operator —— 一个干员（数据 + 查询；怎么画在 render.cpp）
// ============================================================
class Operator {
public:
    Cell cell;               // 所在格（row/col 打包成一个 Cell）
    int id;                // type 现在只是「干员编号 / 职业标签」
    int hp;                  // 当前血量（实时；被敌人攻击时减少）
    int maxHp;               // 最大血量（干员自己的属性，来自 OP_DEF，不由职业推）
    int cost;                // 部署费用（同上，干员自己的属性）
    const char* name;        // 干员名（同上，干员自己的属性，不由职业推）
    CombatStats cs;          // 战斗属性（攻击力/间隔/范围/类型/防御/法抗）
    int   blockCount;        // 阻挡数：最多同时挡住几个敌人（来自 OP_DEF，不由职业推）
    int   blockUsed = 0;     // 本帧已用掉几个阻挡位（每帧重算的临时计数，非持久属性）
    TargetMode target;       // 索敌模式（部署时拷自 OP_DEF[type].target，之后可单独修改这一个干员）
    float atkTimer;          // 攻击计时器
    float atkAnim;           // 攻击动画剩余时间（>0 时立绘摇一下）

    // 构造：从 OP_DEF[op_id] 取该干员的血量/费用/名字/战斗属性/阻挡数/索敌模式来初始化
    // （体见 game.cpp；可对照 Enemy 的构造函数），放在 c 格。
    Operator(Cell c, int op_id);

    // 按干员编号 op_id 查数据（部署前还没有实例时用；都从 OP_DEF 取，不是按职业写死；体见 game.cpp）。
    // 这几个是 static：没有对象、只按类型查，和下面「需要一个具体干员实例」的成员函数正好对照。
    static int         costOf(int op_id);   // 部署费用
    static const char* nameOf(int op_id);   // 干员名
    static int         role  (int op_id);   // 职业（OP_SNIPER/DEFENDER/CASTER）

    // c 格是否落在本干员攻击范围内（Chebyshev 方形：横竖格距都 ≤ 射程半径）（体见 game.cpp）。
    bool  covers(Cell c) const;

    // —— 一个干员「对自己做的事」（封装：自己管自己的血量/攻击节奏/索敌；体全见 game.cpp）——
    float hpRatio() const;                    // 血条比例 = hp/maxHp（画血条用）
    void  takeDamage(const CombatStats& atk); // 挨一下：按自身防御/法抗算实伤
    bool  attackReady(float dt);              // 衰减出手动画 + 推进攻击计时器；攒够 cs.interval 返回 true
    void  onAttack();                         // 出手了：计时器归零 + 触发立绘摇一下
    void  holdAttack();                       // 没目标：计时器保持就绪，一有目标立刻打
};


// ---------- 界面几何（纯数学：给定编号/格子算出屏幕矩形）----------
// 放在后端是因为「点击判定」要用；前端画按钮时也调它，两边共用同一份坐标，保证点哪画哪一致。

// 第 op_id 张干员卡在底部部署栏里的矩形。
inline sf::FloatRect deployCardRect(int op_id)
{
    float cardW = float(DEPLOY_H) - 12.f;
    float gap   = 10.f;
    float x = 12.f + op_id * (cardW + gap);
    float y = float(BOARD_H) + 6.f;
    return sf::FloatRect({x, y}, {cardW, cardW});
}

// 撤退按钮的矩形：浮在 cell 干员头顶。
inline sf::FloatRect retreatButtonRect(Cell cell)
{
    const float bs = 46.f;                    // 按钮边长
    sf::Vector2f c = cellCenter(cell);
    float top = c.y - CELL_H * 0.45f - bs / 2.f;   // 抬到干员头顶附近
    if (top < 2.f) top = 2.f;                 // 别顶出画面
    return sf::FloatRect({c.x - bs / 2.f, top}, {bs, bs});
}


// 关卡可调参数 GameConfig 已挪到 config.h（本局初始费用/回费/生命/上限在那里调）。


// ============================================================
//  class Game —— 游戏状态 + 敌人/干员集合 + 编排（全部逻辑，无绘制）
// ============================================================
class Game {
public:
    int  dp, life;              // 初始值来自 GameConfig（见构造函数）
    int  wave = 0, remainingEnemies = 0;
    int  enemiesTotal = 0;      // 本关敌人总数（用于「已击杀/总数」显示；击杀=离场=总数-剩余）
    bool gameOver = false, victory = false;
    int  selectedId = -1;     // 当前选中的干员卡（-1 = 未选）
    Cell retreat{ -1, -1 };     // 正弹出撤退按钮的干员所在格（{-1,-1} = 没有）
    float dpTimer = 0.f;
    float dpInterval;           // 每隔多少秒 +1 DP（来自 GameConfig）
    int   maxDeployed;          // 场上最多部署几个干员（来自 GameConfig）
    float opCooldown[OP_COUNTS] = {};   // 每种干员的再部署冷却（秒），>0=冷却中（{} = 全部初始为 0，随 OP_COUNTS 自动伸缩）

    std::vector<Enemy>      enemies;
    std::vector<Operator>   operators;
    std::vector<Projectile> projectiles;   // 飞行中的弹体（纯视觉）

    // 用一组参数开局（不传则全用默认）。先把参数存进成员，再排出怪。
    Game(GameConfig cfg = {})
        : dp(cfg.startDp), life(cfg.startLife),
          dpInterval(cfg.dpInterval), maxDeployed(cfg.maxDeployed)
    {
        spawnWaves();
    }

    // —— 逻辑主流程（实现见 game.cpp）——
    void spawnWaves();
    void update(float dt);
    void resolveCombat(float dt);
    void cullDead();

    // —— 查询 ——
    Operator* operatorAt(Cell c);
    Enemy*    findEnemyInRange(const Operator& op);
    const Operator* selectedOperator() const;   // 当前被点选（显示信息卡/撤退按钮）的干员；供前端读

    // —— 输入 ——
    void handleClick(float mx, float my);   // mx,my 已是逻辑坐标（main 里换算好）

    // —— 放置 / 撤退规则 ——
    bool canPlaceHere(Cell c, int op_id) const;
    bool isCellOccupied(Cell c) const;
    bool isOpDeployed(int op_id) const;
    bool tryPlaceOperator(Cell c, int op_id);
    bool retreatAt(Cell c);
};
