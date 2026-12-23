// ============================================================
//  game.cpp —— ⚙️ 后端·规则的「实现」（M5：game.h 里各方法的函数体）
// ============================================================
//  game.h 里各方法只写了声明（一行），真正的函数体在这。
//  这就是「分离编译」：接口(.h) 与 实现(.cpp) 分家。
//  这里只有游戏逻辑，没有一句 window.draw / 没有一张贴图。
// ============================================================

#include "game.h"
#include <cmath>
#include <algorithm>


// 伤害公式（工具，声明在 game.h）：物理 = 攻击力 - 目标防御；法术 = 攻击力 ×(1 - 目标法抗)；都不低于攻击力的 5%。
int computeDamage(const CombatStats& a, const CombatStats& d)
{
    int base   = a.magic ? int(std::lround(a.atk * (1.0 - d.resist))) : (a.atk - d.def);
    int minDmg = int(std::ceil(0.05 * a.atk));
    return std::max(base, minDmg);
}


// ---------- Unit（基类：血量 + 战斗节奏，Enemy/Operator 共用）----------

// 血条比例 = 当前血量 / 最大血量（画血条用）。
float Unit::hpRatio() const { return float(hp) / float(maxHp); }

// 挨一下打：按自身防御/法抗把攻击换算成实际伤害扣血。
void Unit::takeDamage(const CombatStats& atk) { hp -= computeDamage(atk, cs); }

// 推进攻击节奏：先衰减出手动画，再累加攻击计时器；攒够一个攻击间隔就返回 true（该出手了）。
bool Unit::attackReady(float dt)
{
    if (atkAnim > 0.f) { atkAnim -= dt; if (atkAnim < 0.f) atkAnim = 0.f; }
    atkTimer += dt;
    return atkTimer >= cs.interval;
}

void Unit::onAttack()   { atkTimer = 0.f; atkAnim = ATK_ANIM_TIME; }   // 出手了：计时器归零 + 触发摇一下
void Unit::holdAttack() { atkTimer = cs.interval; }                    // 没目标：保持就绪，一有目标立刻打


// ---------- Enemy ----------

// 构造：从 ENEMY_DEF[t] 取该种敌人的血量/移速/能否被阻挡/战斗属性来初始化（成员初始化列表）。
// 先调基类 Unit 的构造（填血量 + 战斗属性 + 攻击计时器），再初始化敌人特有的字段。
Enemy::Enemy(Cell start, int rid, int t, int id_, float startDelay)
    : Unit(ENEMY_DEF[t].maxHp, ENEMY_DEF[t].cs),
      cell(start), prev(start), routeId(rid), pathIndex(0), type(t), id(id_),
      blockable(ENEMY_DEF[t].blockable), alive(true), blocked(false),
      stepTime(ENEMY_DEF[t].stepTime), step(startDelay) {}

// 每格用时：spawnWaves 排错峰出场时按 type 查表（实例还没造出来）。
float Enemy::stepTimeOf(int t) { return ENEMY_DEF[t].stepTime; }

// 是否已进场（step<0 = 还在场外排队错峰出场）。
bool Enemy::onField() const { return step >= 0.f; }

// 移动一步。blocked=true（同格有干员挡住）时停在原地专心打、不前进。
// 走到终点 E 返回 true（这只漏进了蓝门）。
bool Enemy::update(float dt, bool blocked)
{
    step += dt;
    if (step >= stepTime)
    {
        if (blocked) { step = stepTime; return false; }   // 被干员挡住：不走（战斗结算里去打它）
        step -= stepTime;
        // 沿有序路线前进一格：按下标 pathIndex 取下一个路点（支持绕圈/重复经过同一格）。
        const std::vector<Cell>& path = routePath(routeId);
        if (pathIndex + 1 >= int(path.size())) { alive = false; return true; }   // 已到序列末尾(终点) → 漏进蓝门
        prev = cell;                                   // 上一格（渲染滑行插值用）
        ++pathIndex;
        cell = path[pathIndex];
    }
    return false;
}

// —— Enemy 特有：takeDamage 重写（复用基类扣血 + 敌人特有的「血空即下场」）——
// 其余 hpRatio/attackReady/onAttack/holdAttack 直接继承 Unit（见上方 Unit 段），这里不必再写。
void Enemy::takeDamage(const CombatStats& atk)
{
    Unit::takeDamage(atk);        // 复用基类：按防御/法抗算实伤扣血
    if (hp <= 0) alive = false;   // 敌人特有：血空了就下场
}


// 技能(Skill)/增益(Buff) 的各子类实现 + skillFor 已挪到 skill.cpp（基类在 skill.h）。


// ---------- Operator ----------

// 构造：从 OP_DEF[op_id] 取该干员的血量/费用/名字/战斗属性/阻挡数/索敌模式来初始化
// （成员初始化列表；可对照上面 Enemy 的构造函数）。
Operator::Operator(Cell c, int op_id)
    : Unit(OP_DEF[op_id].maxHp, OP_DEF[op_id].cs),
      cell(c), id(op_id),
      cost(OP_DEF[op_id].cost), name(OP_DEF[op_id].name),
      blockCount(OP_DEF[op_id].block), target(OP_DEF[op_id].target),
      skill(skillFor(op_id)) {}

// 按干员编号 op_id 查数据（部署前还没有实例时用；都从 OP_DEF 取，不是按职业写死）。
int         Operator::costOf(int op_id) { return OP_DEF[op_id].cost; }   // 部署费用
const char* Operator::nameOf(int op_id) { return OP_DEF[op_id].name; }   // 干员名
int         Operator::role  (int op_id) { return OP_DEF[op_id].role; }   // 职业（OP_SNIPER/DEFENDER/CASTER/VANGUARD）

// c 格是否落在本干员攻击范围内（方形：行差、列差都 ≤ 射程半径）。
bool Operator::covers(Cell c) const
{
    return std::abs(c.row - cell.row) <= cs.rangeRadius &&
           std::abs(c.col - cell.col) <= cs.rangeRadius;
}

// 干员的 hpRatio/takeDamage/attackReady/onAttack/holdAttack 全部继承自基类 Unit（见上方 Unit 段），
// 这里无需再写。（干员没有 alive 字段，倒下由 cullDead 按 hp<=0 处理。）


// ---------- Game：编排 ----------

// 按 SCHEDULE 波次表放兵。复用「step<0 = 还没进场」机制：敌人初始 step = -出场时间，
// 到 0 才进场。同组内每只再错开「前一只的每格用时」（前一只走出出怪口，下一只才进，不堆叠）。
void Game::spawnWaves()
{
    enemies.clear();
    int id = 0;
    for (const SpawnGroup& g : SCHEDULE)                       // 逐组
    {
        float t = g.startTime;
        for (int k : g.types)                                 // 组内逐只，按各自移速错峰
        {
            enemies.push_back(Enemy(routeSpawn(g.route), g.route, k, id++, -t));
            t += Enemy::stepTimeOf(k);
        }
    }
    remainingEnemies = int(enemies.size());
    enemiesTotal     = int(enemies.size());                    // 记住本关敌人总数
}

void Game::update(float dt)
{
    if (gameOver) return;

    elapsed += dt;                                     // 累计游戏时间（来袭预警按它判断波次是否临近）

    dpTimer += dt;                                     // DP 每秒回复
    if (dpTimer >= dpInterval) { dpTimer -= dpInterval; ++dp; }

    for (int op_id = 0; op_id < OP_COUNTS; op_id++)     // 干员再部署冷却倒计时
        if (opCooldown[op_id] > 0.f) { opCooldown[op_id] -= dt; if (opCooldown[op_id] < 0.f) opCooldown[op_id] = 0.f; }

    // 技能：按时间充能；自动技能技力满则释放（一句 op.skill->activate 经基类指针跑到不同子类 = 多态）
    for (Operator& op : operators)
        if (op.skill)
        {
            Skill& sk = *op.skill;                                    // 当前技力 currentSP 就存在这个技能对象里
            if (sk.currentSP < sk.totalSP) sk.currentSP += dt;        // ← 随时间充能：每帧 +dt（这一帧的秒数）
            if (sk.autoTrigger && sk.currentSP >= sk.totalSP)
            {
                sk.activate(op, *this);
                if (sk.fxText && sk.fxText[0] != '\0')                // 空文字 = 不冒特效
                    floatTexts.push_back({ cellCenter(op.cell), sk.fxText });
                sk.currentSP = 0.f;
            }
        }

    // 增益：每帧从「原始属性」重算 cs，再依次叠加所有生效 buff；过期的删掉。
    // 从 base_cs 重算是关键——这样乘法型增益（×1.5）也不会逐帧越滚越高，多 buff 叠加、任意顺序都稳定。
    for (Operator& op : operators)
    {
        op.cs = op.base_cs;                                 // 从原始属性起步（清掉上一帧叠加的效果）
        for (auto& b : op.buffs) b->apply(op.cs);           // 依次叠加每个 buff（← 多态：各改各的）
        for (size_t i = 0; i < op.buffs.size(); )           // 倒计时 + 过期移除（照 cullDead 的索引删除写法）
        {
            op.buffs[i]->remaining -= dt;
            if (op.buffs[i]->remaining <= 0.f) op.buffs.erase(op.buffs.begin() + i);   // buff 析构时 unique_ptr 自动销毁
            else ++i;
        }
    }

    // 1) 移动：同格有干员就可能被挡，但每个干员最多挡「阻挡数(blockCount)」个敌人，多出来的放行
    for (Operator& op : operators) op.blockUsed = 0;   // 每帧先把各干员的「已挡数」清零
    for (Enemy& e : enemies)
        if (e.alive)
        {
            bool blocked = false;
            if (e.onField() && e.blockable)                // 幽灵(blockable=false)无视阻挡：不停步、不占阻挡位
            {
                Operator* op = operatorAt(e.cell);
                if (op && op->blockUsed < op->blockCount) { blocked = true; ++op->blockUsed; }   // 还有空位才挡
            }
            e.blocked = blocked;                       // 存回：供绘制错开 + 战斗结算判定
            if (e.update(dt, blocked)) --life;         // 漏进蓝门 → 扣血
        }

    resolveCombat(dt);                                 // 2) 战斗结算
    cullDead();                                        // 3) 清理阵亡/漏掉的单位

    for (Projectile& p : projectiles) p.t += dt;       // 推进弹体，飞完就回收
    projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(),
                      [](const Projectile& p){ return p.t >= p.dur; }), projectiles.end());

    for (FloatText& f : floatTexts) f.t += dt;         // 推进技能飘字，飘完就回收
    floatTexts.erase(std::remove_if(floatTexts.begin(), floatTexts.end(),
                     [](const FloatText& f){ return f.t >= f.dur; }), floatTexts.end());

    // 4) 剩余敌人 = 队列里还剩几个（含未进场的）；再判胜负
    remainingEnemies = int(enemies.size());
    if (life <= 0)                  { gameOver = true; victory = false; }
    else if (remainingEnemies <= 0) { gameOver = true; victory = true;  }
}

// 每帧战斗结算：干员打射程内第一个敌人；敌人打同格挡住自己的干员。
void Game::resolveCombat(float dt)
{
    for (Operator& op : operators)                     // —— 干员攻击 ——
    {
        if (!op.attackReady(dt)) continue;             // 推进冷却；没到攻击间隔就跳过
        Enemy* target = findEnemyInRange(op);
        if (target)
        {
            target->takeDamage(op.cs);                 // 敌人自己按防御/法抗算实伤、血空则下场
            op.onAttack();                             // 计时器归零 + 触发出手动画

            // 远程干员(rangeRadius>0)开火 → 弹体只记「谁发的」(op.id)，前端据此按 <asset>_hit 取贴图/色/旋转
            if (op.cs.rangeRadius > 0)
            {
                sf::Vector2f a = cellCenter(op.cell);  a.y -= CELL_H * 0.2f;
                sf::Vector2f b = cellCenter(target->cell);
                float dur = std::max(0.06f, std::hypot(b.x - a.x, b.y - a.y) / PROJECTILE_SPEED);
                projectiles.push_back(Projectile{ a, b, 0.f, dur, op.id });
            }
        }
        else op.holdAttack();                          // 没目标：保持就绪，一有目标立刻打
    }

    for (Enemy& e : enemies)                           // —— 敌人攻击（只打「挡住自己」的那个干员）——
    {
        if (!e.alive || !e.onField()) continue;
        if (!e.attackReady(dt)) continue;              // 推进冷却；没到攻击间隔就跳过
        // 只有被挡住(blocked)才和干员交战；路过同格但没被挡的敌人不打（阻挡满了从旁边溜过去）
        Operator* target = e.blocked ? operatorAt(e.cell) : nullptr;
        if (target) { target->takeDamage(e.cs); e.onAttack(); }
        else          e.holdAttack();
    }
}

// 清理：干员阵亡 → 进再部署冷却并移除；敌人漏掉/被击杀 → 移除。
void Game::cullDead()
{
    for (size_t i = 0; i < operators.size(); )
    {
        if (operators[i].hp <= 0)
        {
            opCooldown[operators[i].id] = DEPLOY_COOLDOWN;   // 复用「再部署冷却」
            if (retreat == operators[i].cell)
                retreat = { -1, -1 };                          // 正弹着它的撤退按钮就收起
            operators.erase(operators.begin() + i);            // 阵亡移除：干员析构时 unique_ptr 自动销毁它的技能对象
        }
        else i++;
    }
    for (size_t i = 0; i < enemies.size(); )
    {
        if (!enemies[i].alive) enemies.erase(enemies.begin() + i);   // 漏掉(update置false)或被击杀
        else i++;
    }
}

// c 格上的干员指针（没有则 nullptr）。
Operator* Game::operatorAt(Cell c)
{
    for (Operator& o : operators)
        if (o.cell == c) return &o;
    return nullptr;
}

// 干员的攻击目标：射程内的敌人中，按该干员的索敌规则(op.target)挑一个。
// switch 放在循环外——每种索敌规则跑自己的一段查找，各自独立、好读。
Enemy* Game::findEnemyInRange(const Operator& op)
{
    switch (op.target)
    {
        case TARGET_NEAREST_EXIT:   // 离出口最近：扫一遍够得着的敌人，留最靠近门的
        {
            Enemy* best = nullptr;
            for (Enemy& e : enemies)
            {
                if (!e.alive || !e.onField() || e.hp <= 0 || !op.covers(e.cell)) continue;
                if (!best || dist2ToNearestExit(e.cell) < dist2ToNearestExit(best->cell)) best = &e;
            }
            return best;
        }
        case TARGET_HIGHEST_DEF:    // 防御最高：扫一遍，留防御最高的
        {
            Enemy* best = nullptr;
            for (Enemy& e : enemies)
            {
                if (!e.alive || !e.onField() || e.hp <= 0 || !op.covers(e.cell)) continue;
                if (!best || e.cs.def > best->cs.def) best = &e;
            }
            return best;
        }
        case TARGET_LOWEST_DEF:    // 防御最低：扫一遍，留防御最低的
        {
            Enemy* best = nullptr;
            for (Enemy& e : enemies)
            {
                if (!e.alive || !e.onField() || e.hp <= 0 || !op.covers(e.cell)) continue;
                if (!best || e.cs.def < best->cs.def) best = &e;
            }
            return best;
        }
        case TARGET_BLOCKED_LOWEST_HP:   // 重装：先打「自己正挡住的敌人」里血最低的；没挡住谁则打范围内血最低
        {
            Enemy* best = nullptr;
            // 第一优先：此刻正被本干员阻挡的敌人（在本干员格子上、且本帧被挡住）里，血量最低的
            for (Enemy& e : enemies)
            {
                if (!e.alive || !e.onField() || e.hp <= 0) continue;
                if (!(e.blocked && e.cell == op.cell)) continue;   // 只看「本干员正挡着」的那些
                if (!best || e.hp < best->hp) best = &e;
            }
            if (best) return best;
            // 没挡住任何敌人 → 退而攻击范围内血量最低的
            for (Enemy& e : enemies)
            {
                if (!e.alive || !e.onField() || e.hp <= 0 || !op.covers(e.cell)) continue;
                if (!best || e.hp < best->hp) best = &e;
            }
            return best;
        }
        case TARGET_FIRST:
        default:                    // 默认：射程内「第一个」够得着的敌人
        {
            for (Enemy& e : enemies)
            {
                if (!e.alive || !e.onField() || e.hp <= 0 || !op.covers(e.cell)) continue;
                return &e;
            }
            return nullptr;
        }
    }
}

// 当前被点选（正显示信息卡/撤退按钮）的干员；没有则 nullptr。
const Operator* Game::selectedOperator() const
{
    if (retreat.row < 0) return nullptr;
    for (const Operator& o : operators)
        if (o.cell == retreat) return &o;
    return nullptr;
}

// 鼠标左键（mx,my 已是逻辑坐标）：撤退按钮 / 干员卡 / 棋盘，分情况处理。
void Game::handleClick(float mx, float my)
{
    if (gameOver) return;

    // 1) 撤退按钮正弹着，且点在按钮上 → 确认撤退（移走干员 + 进入再部署冷却）
    if (retreat.row >= 0 &&
        retreatButtonRect(retreat).contains(sf::Vector2f{mx, my}))
    {
        retreatAt(retreat);
        retreat = { -1, -1 };                            // 收起按钮
        return;
    }

    // 1.5) 技能图标命中：点选干员的技能图标 → 手动技能且就绪则释放
    if (retreat.row >= 0 && skillButtonRect(retreat).contains(sf::Vector2f{mx, my}))
    {
        activateSkillAt(retreat);
        return;
    }

    // 2) 点干员卡 → 选中（顺便收起撤退按钮）
    for (int op_id = 0; op_id < OP_COUNTS; op_id++)
        if (deployCardRect(op_id).contains(sf::Vector2f{mx, my}))
        {
            selectedId = op_id;
            retreat = { -1, -1 };
            return;
        }

    // 3) 点棋盘
    if (mx < BOARD_W && my < BOARD_H)
    {
        Cell c{ int(my / CELL_H), int(mx / CELL_W) };    // 像素 → 格子(行,列)

        // 3a) 点到已部署的干员 → 切换它头顶的撤退按钮（再点同一个 = 收起）
        if (isCellOccupied(c))
        {
            if (retreat == c) retreat = { -1, -1 };
            else              retreat = c;
            selectedId = -1;                           // 撤退与部署互斥
            return;
        }

        // 3b) 点空格子：收起撤退按钮；若选了干员卡就尝试部署
        retreat = { -1, -1 };
        if (selectedId >= 0 && tryPlaceOperator(c, selectedId))
            selectedId = -1;                           // 部署成功 → 取消选中
    }
}

// 放置规则：由干员【职业】决定——重装(OP_DEFENDER)近战→地面 '#'；其余(狙击/术师)远程→高台 'P'。
bool Game::canPlaceHere(Cell c, int op_id) const
{
    if (c.row < 0 || c.row >= GRID_H || c.col < 0 || c.col >= GRID_W) return false;
    char t = map[c.row][c.col];
    // 由职业定站位：近战(重装 OP_DEFENDER / 先锋 OP_VANGUARD)→地面 '#'；远程(狙击/术师)→高台 'P'。
    bool ground = (OP_DEF[op_id].role == OP_DEFENDER || OP_DEF[op_id].role == OP_VANGUARD);
    return ground ? (t == '#') : (t == 'P');
}
bool Game::isCellOccupied(Cell c) const
{
    for (const Operator& o : operators)
        if (o.cell == c) return true;
    return false;
}
bool Game::isOpDeployed(int op_id) const                 // 这种干员是不是已经有一个在场上了
{
    for (const Operator& o : operators)
        if (o.id == op_id) return true;
    return false;
}
bool Game::tryPlaceOperator(Cell c, int op_id)
{
    if (!canPlaceHere(c, op_id))       return false;   // 地形不对
    if (isCellOccupied(c))             return false;   // 一格只能一个干员
    if (isOpDeployed(op_id))         return false;   // 同种干员只能有一个在场
    if (opCooldown[op_id] > 0.f)       return false;   // 还在再部署冷却中
    if (int(operators.size()) >= maxDeployed) return false;   // 场上干员已达上限
    if (dp < Operator::costOf(op_id))  return false;   // DP 不够
    operators.push_back(Operator(c, op_id));
    dp -= Operator::costOf(op_id);
    return true;
}
// 手动撤退：格子上有干员就移走，返还部署费的一半，并让该种干员进入再部署冷却。
// （只有主动撤退才返费；阵亡走 cullDead，不返。）
bool Game::retreatAt(Cell c)
{
    for (size_t i = 0; i < operators.size(); i++)
        if (operators[i].cell == c)
        {
            dp += operators[i].cost / 2;                       // 返还部署费一半（向下取整）
            opCooldown[operators[i].id] = DEPLOY_COOLDOWN;
            operators.erase(operators.begin() + i);            // 撤退移除：干员析构时 unique_ptr 自动销毁它的技能对象
            return true;
        }
    return false;
}

// 点技能图标：该格干员若技能是「手动」且已就绪，就释放（自动技能不受此影响，满了会自己放）。
void Game::activateSkillAt(Cell c)
{
    for (Operator& op : operators)
        if (op.cell == c && op.skill && !op.skill->autoTrigger && op.skill->currentSP >= op.skill->totalSP)
        {
            op.skill->activate(op, *this);
            if (op.skill->fxText && op.skill->fxText[0] != '\0')     // 空文字 = 不冒特效
                floatTexts.push_back({ cellCenter(op.cell), op.skill->fxText });
            op.skill->currentSP = 0.f;
            return;
        }
}
