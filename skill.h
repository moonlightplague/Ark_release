#pragma once
// ============================================================
//  skill.h —— 🎯 干员技能(Skill) + 增益(Buff)：两个「多态」抽象基类（M5 主角）
// ============================================================
//  技能/增益的全部代码集中在这一模块：本文件放【两个抽象基类 + skillFor 声明】，
//  各【子类 + skillFor 实现】在配套的 skill.cpp。
//  Skill/Buff 的方法参数都是「引用」，所以这里前向声明 CombatStats/Operator/Game 就够，
//  不必 include game.h —— 避免循环包含。反过来 game.h 会 include 本文件（因为 Operator
//  里持有 unique_ptr<Skill> / vector<unique_ptr<Buff>>，得先看见这两个基类）。
// ============================================================

#include <memory>       // std::unique_ptr（干员独占自己的技能对象）

struct CombatStats;   // 前向声明（Buff::apply 的参数是引用，够用）
class  Operator;      // 前向声明（Skill::activate 的参数是引用）
class  Game;


// ============================================================
//  class Skill —— 干员技能：抽象基类（这一步的「多态」主角）
// ============================================================
//  每种技能 = 一个 Skill 子类：写一个构造函数（把「技能名 / 初始·满技力 / 自动还是
//  手动 / 触发飘字」这几项固定属性传给基类）+ 实现「行为」activate。每个干员部署时用
//  skillFor 造一个属于自己的技能对象、用 unique_ptr 独占（见 Operator::skill）；
//  当前技力 currentSP 就存在技能对象里，各攒各的（不共享、不放在 Operator 上）。
//  引擎里一句 op.skill->activate(op, *this) 经基类指针跑到不同子类 = 运行时多态。
class Skill {
public:
    const char* name;         // 技能名（将来 UI 显示）
    float       initialSP;   // 初始SP
    float       totalSP;   // 满SP
    float       currentSP;   // 当前SP
    bool        autoTrigger;  // true=技力满自动放；false=手动（点技能图标触发，见 activateSkillAt）
    const char* fxText = "";       // 触发时冒出的特效文字（如 "+C"）；空串 = 不冒字（怎么画、什么颜色都在前端）

    // 构造函数：子类在自己的构造函数里调用它，把上面这些固定属性传进来
    // （这就是「派生类构造时、先把基类部分构造好」的典型用法）。
    Skill(const char* name_, float initialSP_, float totalSP_, bool autoTrigger_, const char* fxText_)
        : name(name_), initialSP(initialSP_), totalSP(totalSP_), currentSP(initialSP_), autoTrigger(autoTrigger_), fxText(fxText_) {}
    virtual ~Skill() = default;

    virtual void activate(Operator& self, Game& game) const = 0;   // 放技能：各子类各写各的（← 多态点）
};

// 为这个干员「创建」它的技能对象；该干员没技能就返回空 unique_ptr（=nullptr）。（体见 skill.cpp）
// 返回 unique_ptr：所有权直接交给干员，干员析构时自动 delete —— 无需谁手动释放。
std::unique_ptr<Skill> skillFor(int op_id);


// ============================================================
//  class Buff —— 干员增益：抽象基类（M5 第二个「多态」层次，和 Skill 并列）
// ============================================================
//  每种增益 = 一个 Buff 子类，重写 apply：把自己的效果「叠加」到干员的有效属性 cs 上。
//  关键玩法：每帧先把 cs 从原始属性 base_cs 重算，再依次跑每个生效 buff 的 apply——
//  所以乘法型增益（×1.5）也不会逐帧越滚越高，多个 buff 叠加、任意顺序都稳定。
//  过期（remaining<=0）就从干员的列表里删掉，下一帧重算自然不再包含它，无需「还原」。
class Buff {
public:
    float remaining;                 // 剩余生效时间（秒）；每帧 -dt，<=0 时被移除
    const char* label;               // 生效时显示在干员脚下的绿色小字（如 "攻击"）；空串 = 不显示（怎么画、什么颜色在前端）
    Buff(float duration, const char* label_) : remaining(duration), label(label_) {}
    virtual ~Buff() = default;

    virtual void apply(CombatStats& cs) const = 0;   // 把增益叠加到有效属性上（← 多态点，各子类各改各的）
};
