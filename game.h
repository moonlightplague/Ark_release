#pragma once
// ============================================================
//  game.h —— ⚙️ 后端·规则（M5：继承与多态；8 干员，技能 Skill + 增益 Buff 双多态层次）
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
#include <memory>       // std::unique_ptr（干员独占自己的技能对象）
#include "skill.h"      // 干员技能 Skill + 增益 Buff 的抽象基类（下面 Operator 里要持有它们）


// ---------- 坐标 / 几何：Cell + 运算符重载 ----------
// 给自定义类型写运算符，把满屏的「a.row==b.row && a.col==b.col」、邻格偏移
// 写得像数学一样清爽。这就是「运算符重载」这一课的现实用武之地。
struct Cell {
    int row = 0, col = 0;
};

inline bool operator==(Cell a, Cell b) { return a.row == b.row && a.col == b.col; }  // 同一格?
inline bool operator!=(Cell a, Cell b) { return !(a == b); }
inline Cell operator+ (Cell a, Cell b) { return { a.row + b.row, a.col + b.col }; }   // 坐标相加（走一步/取邻格）
inline Cell operator- (Cell a, Cell b) { return { a.row - b.row, a.col - b.col }; }   // 坐标相减（两格之差 = 位移向量）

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

// 到最近蓝门(E)的「直线距离的平方」。地图可能有多个蓝门，取最近那个。
// 只看格子间的直线距离，不管路线。（比远近用平方即可，见上方的 norm2）
inline int dist2ToNearestExit(Cell c)
{
    int best = -1;
    for (int r = 0; r < GRID_H; ++r)
        for (int col = 0; col < GRID_W; ++col)
            if (map[r][col] == 'E')
            {
                int d2 = norm2(c - Cell{ r, col });
                if (best < 0 || d2 < best) best = d2;
            }
    return best;
}

// ---------- 敌人行进路线（方向 + 步数 游程压缩）----------
// 每条路线 = { 起点 start, [(方向, 步数)...] }：从出怪口 start 出发，按每段「朝 dir 走 count 格」依次前进，
// 展开成一串有序格子（含每个中间格），最后一格 = 终点(蓝门)。想绕圈/自交就让方向来回或成环——
// 同一格会在序列里重复出现，敌人按下标 pathIndex 沿序列前进、不会歧义。换路线只改这张表。
const int NUM_ROUTES = 5;

struct RouteStep { Cell dir; int count; };            // 朝 dir 方向走 count 格（dir 用 DIR_LEFT/UP/DOWN/RIGHT）
struct RouteDef  { Cell start; std::vector<RouteStep> steps; };

const RouteDef ROUTE_DEF[NUM_ROUTES] = {
    { {1, 10}, { {DIR_LEFT, 5}, {DIR_DOWN, 3}, {DIR_LEFT, 5} } },   // 路线0：上口(1,10) → 下终点(4,0)
    { {3, 10}, { {DIR_LEFT, 4}, {DIR_UP,   3}, {DIR_LEFT, 6} } },   // 路线1：下口(3,10) → 上终点(0,0)
    { {1, 10}, { {DIR_LEFT, 5}, {DIR_UP,   1}, {DIR_LEFT, 5} } },   // 路线2：上口(1,10) → 上终点(0,0)
    { {3, 10}, { {DIR_LEFT, 5}, {DIR_DOWN, 1}, {DIR_LEFT, 5} } },   // 路线3：下口(3,10) → 下终点(4,0)
    { {1, 10}, { {DIR_LEFT, 5}, {DIR_DOWN, 3}, {DIR_LEFT, 4}, {DIR_UP, 4}, {DIR_RIGHT, 4}, {DIR_DOWN, 4}, {DIR_LEFT, 5} } },   // 路线4：boss路线
};

// 某条路线的起点(出怪口) = 路线表里的 start。
inline Cell routeSpawn(int rid) { return ROUTE_DEF[rid].start; }

// 一条路线展开后的有序格子序列（起点 + 每步逐格；绕圈时同格重复出现）。敌人移动、来袭预警画线都用它。
// ROUTE_DEF 是常量、路线固定，首次调用时构建、之后复用（返回引用，免每步重新展开/分配）。
inline const std::vector<Cell>& routePath(int rid)
{
    static std::vector<Cell> cache[NUM_ROUTES];
    static bool built = false;
    if (!built)
    {
        for (int r = 0; r < NUM_ROUTES; ++r)
        {
            Cell cur = ROUTE_DEF[r].start;
            cache[r].push_back(cur);
            for (const RouteStep& s : ROUTE_DEF[r].steps)
                for (int i = 0; i < s.count; ++i) { cur = cur + s.dir; cache[r].push_back(cur); }
        }
        built = true;
    }
    return cache[rid];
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
const int ENEMY_TYPES = 7;
const int ENEMY_SLUG = 0, ENEMY_SOLDIER = 1, ENEMY_GHOST = 2, ENEMY_SHIELD = 3, ENEMY_SWORDSMAN = 4, ENEMY_BUTCHER = 5, ENEMY_BIGBOB = 6;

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
    { "盾兵",   "shield",  6000, 4.0f, true,  sf::Color( 90, 110, 150), { 500, 2.5f, 0, false, 800, 0.10f } },  // ENEMY_SHIELD（肉盾：高血/高防/慢）
    { "魔剑士",   "swordsman", 2000,  2.2f, true,  sf::Color(120, 200, 170), { 250, 2.0f, 0, true, 110, 0.50f } },  // ENEMY_SWORDSMAN（精英：血略高于士兵、防同士兵、法抗50%）
    { "屠夫",   "butcher",   8000, 3.0f, true,  sf::Color(170,  50,  45), { 700, 2.0f, 0, false, 200, 0.10f } },  // ENEMY_BUTCHER（Boss：血极高、攻较高、防/法抗一般）
    { "大鲍勃", "bigbob",    25000, 3.5f, true,  sf::Color( 90,  45, 100), { 1000, 2.5f, 0, false, 600, 0.20f } },  // ENEMY_BIGBOB（最终Boss：血/攻/防都极高、法抗不高）
};


// ---------- 出兵编排（波次表）----------
// 一组出兵：从 startTime 秒起、在 route 号路线上，按 types 依次放出敌人（组内按各自移速错峰，
// 免得堆在出怪口）。想「上下同时出」＝写两组同 startTime、不同 route。加/改波次只动这张表。
struct SpawnGroup {
    float            startTime;   // 该组第一只出场时间（秒，从开局算）
    int              route;       // 走哪条路线（ROUTE_DEF 下标：0=上口, 1=下口）
    std::vector<int> types;       // 依次放出的敌人类型（ENEMY_*）
};

// 各波出场时间（秒；起点值，playtest 后调）。startDp=0 逼玩家先铺先锋滚经济 → 首波晚来、弱。
// 4 阶段：①先锋立足 →②双路+新路线2/3+幽灵 →③盾/精英 →④boss环线(路线4)+杂兵扰乱。
const float T1a = 15.f, T1b = 23.f,  T1c = 31.f;                      // 阶段1
const float T2a = 60.f, T2b = 70.f,  T2c = 85.f;                      // 阶段2
const float T3a = 110.f, T3b = 122.f, T3c = 134.f;                    // 阶段3
const float T4boss = 180.f, T4a = 190.f, T4b = 200.f, T4c = 210.f;   // 阶段4

const std::vector<SpawnGroup> SCHEDULE = {
    // ① 先锋立足（弱/单路）
    { T1a, 0, { ENEMY_SLUG, ENEMY_SLUG, ENEMY_SLUG } },                              // 上路3虫，弱开局
    { T1b, 1, { ENEMY_SLUG, ENEMY_SOLDIER, ENEMY_SOLDIER } },                        // 下路1虫+2士兵
    { T1c, 0, { ENEMY_SOLDIER, ENEMY_SOLDIER, ENEMY_SOLDIER } },                     // 上路3士兵
    // ② 双路 + 新路线2/3 + 幽灵
    { T2a,     0, { ENEMY_SOLDIER, ENEMY_SOLDIER } },                 // 上下双路（同时）
    { T2a,     1, { ENEMY_SOLDIER, ENEMY_SOLDIER } },
    { T2b,     2, { ENEMY_SWORDSMAN } },                     // 路线2 上进上出 + 精英剑士
    { T2b + 2, 3, { ENEMY_SWORDSMAN } },                     // 路线3 下进下出 + 精英剑士
    { T2c,     0, { ENEMY_GHOST, ENEMY_GHOST, ENEMY_SOLDIER, ENEMY_SOLDIER } },      // 幽灵混士兵（幽灵逼远程）
    // ③ 强敌/精英/盾
    { T3a,     1, { ENEMY_SHIELD } },   // 盾兵（逼法术/蕾缪安）
    { T3b,     2, { ENEMY_SWORDSMAN, ENEMY_SOLDIER } },             // 双路精英
    { T3b + 2, 3, { ENEMY_SWORDSMAN, ENEMY_SOLDIER } },
    { T3c,     2, { ENEMY_BUTCHER, ENEMY_SOLDIER, ENEMY_SOLDIER } }, 
    { T3c,     3, { ENEMY_BUTCHER, ENEMY_SLUG, ENEMY_SLUG } },             // 屠夫准boss + 杂兵
    // ④ 终局 boss 环线 + 杂兵扰乱
    { T4boss,  4, { ENEMY_BIGBOB } },                                                // 大鲍勃走路线4环线
    { T4a,     2, { ENEMY_SLUG, ENEMY_SLUG, ENEMY_SLUG } },                 // 杂兵扰乱
    { T4a,     3, { ENEMY_SLUG, ENEMY_SLUG, ENEMY_SLUG } }, 
    { T4b,     2, { ENEMY_SOLDIER, ENEMY_SOLDIER } },
    { T4b,     3, { ENEMY_SOLDIER, ENEMY_SOLDIER } },                                    // 士兵扰乱
    { T4c,     2, { ENEMY_SWORDSMAN } },                     // 再一股杂兵
    { T4c,     3, { ENEMY_SWORDSMAN } },                     // 再一股杂兵
};


// 干员编号（op_id，= OP_DEF 的下标；按干员名命名）。
// （任务6 会在这里再加一个 OP_SILVERASH = 7、并把 OP_COUNTS 改成 8——「加一行 = 多一个干员」。）
const int OP_COUNTS  = 7;
const int OP_EXUSIAI = 0, OP_SHU = 1, OP_LOGOS = 2, OP_EYJAFJALLA = 3, OP_YU = 4, OP_LEMUEN = 5, OP_SAILEACH = 6;

// 职业常量（干员的「职业」；OP_DEF.role 用它，canPlaceHere 也据此定站位）。
const int OP_SNIPER = 0, OP_DEFENDER = 1, OP_CASTER = 2, OP_VANGUARD = 3;   // 先锋(Vanguard)：近战站地面（回费/光环等技能见 skillFor）


// 索敌模式：干员在射程内多个敌人里挑哪一个打。每个干员在 OP_DEF 里选一种（用「枚举 + switch」分派）。
// 加一种索敌 ＝ 加一个枚举值 + 在 findEnemyInRange 的 switch 里加一个 case（各跑一段查找）。
enum TargetMode {
    TARGET_FIRST,        // 列表最先（= 现有默认）
    TARGET_NEAREST_EXIT, // 离蓝门（出口）最近，多门取最近——逻各斯/艾雅等远程用
    TARGET_HIGHEST_DEF,  // 防御力最高优先（专打高防目标）——蕾缪安用
    TARGET_LOWEST_DEF,  // 防御力最低优先（专打低防目标）——能天使用
    TARGET_BLOCKED_LOWEST_HP, // 优先打「自己正挡住的敌人」里血量最低的；没挡住谁则打范围内血量最低——重装(余/黍)用
};

// ---------- 干员数据表 ----------
// 一个干员的核心数据：名字/职业/美术前缀/费用/血量/战斗属性/弹道旋转/阻挡数/索敌。
//   美术全部按名派生：operator/<asset>_fig|_model.png、弹道 effect/<asset>_hit.png；
//   主题色（UI）按【职业】在前端取（见 render.cpp 的 ROLE_COLOR）——数据表里不放任何美术/颜色信息。
struct OperatorDef {
    const char* name;    // 干员名（能天使/黍/逻各斯/艾雅法拉…）
    int         role;    // 职业：OP_SNIPER/DEFENDER/CASTER/VANGUARD（canPlaceHere 定站位；前端按它取主题色）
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
    { "能天使",   OP_SNIPER,   "exusiai",    15, 1700, { 300, 1.5f, 2, false,  50, 0.00f }, true,  1, TARGET_LOWEST_DEF },  // OP_EXUSIAI（狙击→高台；子弹转向）
    { "黍",     OP_DEFENDER, "shu",  23, 3200, { 250, 2.5f, 0, false, 300, 0.10f }, false, 3, TARGET_BLOCKED_LOWEST_HP },  // OP_SHU（重装→地面，挡3；索敌=先打自己挡住的敌人里血最低）
    { "逻各斯",     OP_CASTER,   "logos",      19, 1500, { 500, 2.0f, 1, true,    0, 0.10f }, false, 1, TARGET_NEAREST_EXIT },  // OP_LOGOS（术师→高台，法球旋转）
    { "艾雅法拉", OP_CASTER,   "eyjafjalla", 18, 1600, { 400, 2.0f, 1, true,    0, 0.20f }, false, 1, TARGET_NEAREST_EXIT },  // OP_EYJAFJALLA（术师→高台，火球不转）
    { "余",       OP_DEFENDER, "yu",         22, 3500, { 200, 2.5f, 0, false, 350, 0.15f }, false, 3, TARGET_BLOCKED_LOWEST_HP },  // OP_YU（重装→地面，挡3，法抗10%；索敌=先打自己挡住的敌人里血最低）
    { "蕾缪安",   OP_SNIPER,   "lemuen",     28,  900, { 400, 5.0f, 99, true,   0, 0.10f }, true, 1, TARGET_HIGHEST_DEF }, // OP_LEMUEN（狙击→高台；魔法子弹打法术、全图 range99、打防御最高）
    { "琴柳",     OP_VANGUARD, "saileach",   10, 1100, { 0, 99999.0f, 0, false, 100, 0.10f }, false, 0, TARGET_NEAREST_EXIT },      // OP_SAILEACH（先锋→地面，近战无弹道；数值暂 copy「余」，待你自己填）
    // ★任务6：在这里加一行「凛御银灰」（先锋，asset="silverash"），并把上面的 OP_COUNTS 改成 8、补上 OP_SILVERASH = 7。
};


// 一枚飞行中的弹体（纯视觉）：从 from 直线飞到 to，t 到 dur 就消失。
// 后端只负责「记下这一枪从哪飞到哪、是哪种」，怎么画由前端管。
struct Projectile {
    sf::Vector2f from, to;   // 起点(干员) / 终点(开火时目标格中心)
    float t = 0.f;           // 已飞时间
    float dur = 0.15f;       // 总飞行时间 = 距离 / PROJECTILE_SPEED
    int   opId = 0;        // 哪个干员发的（前端据此取 <asset>_hit 贴图 / 职业色 / 是否旋转）
};


// 一条冒出的技能飘字（纯视觉）：从 pos 向上飘、t 到 dur 淡出消失。
// 后端只记「在哪冒、冒什么字」（文字来自技能的 fxText）；怎么画、什么颜色由前端定（一律金色）。
struct FloatText {
    sf::Vector2f pos;         // 冒出位置（干员格中心）
    std::string  text;        // 特效文字（拷自 skill.fxText）
    float        t   = 0.f;   // 已存在时间
    float        dur = 0.9f;  // 总时长（秒）
};


// ============================================================
//  class Unit —— 敌人与干员的共同基类（血量 + 战斗节奏）
// ============================================================
//  Enemy 和 Operator 都「有血量、会攒攻击节奏、会挨打」——这几段代码原来
//  在两个类里逐字重复。把它们提到一个共同基类 Unit、两者 public 派生，
//  就是「继承 = 提取共同基类」。（本步是朴素继承，不涉及 virtual / 多态。）
class Unit {
public:
    int   hp;        // 当前血量（实时；被攻击时减少，血条跟着变）
    int   maxHp;     // 最大血量（画血条用）
    CombatStats cs;  // 「有效」战斗属性：= base_cs 叠加所有生效 buff 后的值（战斗结算读它）
    CombatStats base_cs;  // 原始战斗属性（增益 buff 的重算基准；永不被 buff 改动）
    float atkTimer;  // 攻击计时器：攒够 cs.interval 就打一次
    float atkAnim;   // 攻击动画剩余时间（>0 时贴图摇一下）

    // 派生类构造时调它：血量填满、攻击计时器从「就绪」起步（原来两处一样的初始化）。
    // cs 和 base_cs 同源初始化：还没有 buff 时，有效属性 = 原始属性。
    Unit(int maxHp_, CombatStats cs_)
        : hp(maxHp_), maxHp(maxHp_), cs(cs_), base_cs(cs_), atkTimer(cs_.interval), atkAnim(0.f) {}

    // —— 一个单位「对自己做的事」（实现见 game.cpp）——
    float hpRatio() const;                     // 血条比例 = hp/maxHp
    void  takeDamage(const CombatStats& atk);  // 挨一下：按自身防御/法抗算实伤扣血
    bool  attackReady(float dt);               // 衰减出手动画 + 推进攻击计时器；攒够返回 true
    void  onAttack();                          // 出手了：计时器归零 + 触发摇一下
    void  holdAttack();                        // 没目标：保持就绪，一有目标立刻打
};


// ============================================================
//  class Enemy —— 一个敌人（数据 + 移动逻辑；怎么画在 render.cpp）
// ============================================================
class Enemy : public Unit {
public:
    Cell  cell;              // 当前所在格（row/col 打包成一个 Cell）
    Cell  prev;              // 上一格（渲染平滑滑行时从这里插值过来）
    int   routeId;           // 走第几条路线（ROUTE_DEF 下标）
    int   pathIndex;         // 走到路线序列的第几个格（按它前进，支持绕圈/重复经过同格）
    int   type;              // 敌人种类：ENEMY_SLUG / ENEMY_SOLDIER / ENEMY_GHOST
    int   id;                // 稳定编号：堆在同一格时用来左右错开，避免糊在一起
    bool  blockable;         // 能否被干员阻挡（幽灵=false，无视阻挡）
    // hp / maxHp / cs / atkTimer / atkAnim 继承自基类 Unit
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

    // Enemy 重写 takeDamage：先调基类版扣血，再加敌人特有的「血空即下场」（体见 game.cpp）。
    // 其余 hpRatio/attackReady/onAttack/holdAttack 直接继承 Unit，无需再声明。
    void  takeDamage(const CombatStats& atk);
};


// —— 干员技能 Skill + 增益 Buff 的抽象基类见 skill.h（已在顶部 #include）；
//    各子类 + skillFor 的实现见 skill.cpp。下面的 Operator 就会用到它们。——


// ============================================================
//  class Operator —— 一个干员（数据 + 查询；怎么画在 render.cpp）
// ============================================================
class Operator : public Unit {
public:
    Cell cell;               // 所在格（row/col 打包成一个 Cell）
    int id;                // 干员编号（= OP_DEF 下标；决定数值/美术/技能）
    int cost;                // 部署费用（干员自己的属性，来自 OP_DEF，不由职业推）
    const char* name;        // 干员名（同上，干员自己的属性，不由职业推）
    int   blockCount;        // 阻挡数：最多同时挡住几个敌人（来自 OP_DEF，不由职业推）
    int   blockUsed = 0;     // 本帧已用掉几个阻挡位（每帧重算的临时计数，非持久属性）
    TargetMode target;       // 索敌模式（部署时拷自 OP_DEF[id].target，之后可单独修改这一个干员）
    std::unique_ptr<Skill> skill;   // 本干员「独占」的技能对象（部署时创建、干员析构时自动销毁；空 = 没技能）
    std::vector<std::unique_ptr<Buff>> buffs;   // 本干员身上「正在生效」的增益（和 skill 一样独占、随干员生灭；过期自动删）
    // 当前技力 currentSP 存在技能对象里（见 Skill）；干员自己不再单独存 sp。
    // 用 unique_ptr：干员独占技能、随干员生灭，不必手写析构/拷贝/移动（它就是「谁拥有谁释放」的标准件）。
    // hp / maxHp / cs / base_cs / atkTimer / atkAnim 继承自基类 Unit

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

    // hpRatio/takeDamage/attackReady/onAttack/holdAttack 全部直接继承基类 Unit，无需再声明。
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
    const float bs = 48.f;                    // 按钮边长（与技能图标同大）
    sf::Vector2f c = cellCenter(cell);
    float x = c.x - CELL_W * 0.28f - bs;      // 与技能按钮关于干员中心对称（左上 ↔ 右下）
    float y = c.y - CELL_H * 0.14f - bs;
    if (x < 2.f) x = 2.f;
    if (y < 2.f) y = 2.f;                      // 别顶出画面
    return sf::FloatRect({x, y}, {bs, bs});
}

// 技能图标按钮：浮在 cell 干员右下（与撤退键同大）。
inline sf::FloatRect skillButtonRect(Cell cell)
{
    const float bs = 48.f;
    sf::Vector2f c = cellCenter(cell);
    float x = c.x + CELL_W * 0.28f;            // 干员右下
    float y = c.y + CELL_H * 0.14f;
    if (x + bs > float(BOARD_W)) x = float(BOARD_W) - bs;   // 别出棋盘右/下缘
    if (y + bs > float(BOARD_H)) y = float(BOARD_H) - bs;
    return sf::FloatRect({x, y}, {bs, bs});
}


// 关卡可调参数 GameConfig 已挪到 config.h（本局初始费用/回费/生命/上限在那里调）。


// ============================================================
//  class Game —— 游戏状态 + 敌人/干员集合 + 编排（全部逻辑，无绘制）
// ============================================================
class Game {
public:
    int  dp, life;              // 初始值来自 GameConfig（见构造函数）
    int  remainingEnemies = 0;
    int  enemiesTotal = 0;      // 本关敌人总数（用于「已击杀/总数」显示；击杀=离场=总数-剩余）
    bool gameOver = false, victory = false;
    int  selectedId = -1;     // 当前选中的干员卡（-1 = 未选）
    Cell retreat{ -1, -1 };     // 正弹出撤退按钮的干员所在格（{-1,-1} = 没有）
    float dpTimer = 0.f;
    float elapsed = 0.f;        // 累计游戏时间（秒）——来袭预警按它判断某波是否临近
    float dpInterval;           // 每隔多少秒 +1 DP（来自 GameConfig）
    int   maxDeployed;          // 场上最多部署几个干员（来自 GameConfig）
    float opCooldown[OP_COUNTS] = {};   // 每种干员的再部署冷却（秒），>0=冷却中（全 0；加干员不用改大小）

    std::vector<Enemy>      enemies;
    std::vector<Operator>   operators;
    std::vector<Projectile> projectiles;   // 飞行中的弹体（纯视觉）
    std::vector<FloatText>  floatTexts;     // 冒出的技能飘字（纯视觉）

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
    void activateSkillAt(Cell c);   // 点技能图标：手动技能且就绪则释放
};
