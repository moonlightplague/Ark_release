// ============================================================
//  render.cpp —— 🎨 前端·美术的「实现」（所有贴图 + 所有绘制）
// ============================================================
//  【本项目为什么不用 extern？】
//    可变的全局只有「贴图 / 字体」。它们只被绘制代码用到，于是我们把
//    它们全部关在这一个 .cpp 里、写成 static（文件私有）。既然它们
//    永远不跨文件，别的文件就不需要 extern 去声明它们 —— 一个都不用。
//    这就是「前端/后端分离」顺手带来的好处。
//
//    前端读后端的数据（Game/Enemy/Operator、OP_DEF、map…），
//    但后端对本文件一无所知。
// ============================================================

#include "render.h"
#include <iostream>
#include <string>
#include <cmath>
#include <algorithm>


// ============================================================
//  美术资源（全部 static：文件私有，外面看不到 → 不需要 extern）
// ============================================================
static sf::Font    font;
static bool        hasFont = false;
static sf::Texture levelTex;     // 关卡背景图
static bool        hasLevelTex = false;
static sf::Texture escapeTex;    // 撤退按钮图标（graphics/ui/escape.png）
static bool        hasEscapeTex = false;
static sf::Texture hpBackTex, hpFillTex;   // 血条：空条 / 满条
static bool        hasHpBack = false, hasHpFill = false;
static sf::Texture costTex;                // 部署费用图标
static bool        hasCostTex = false;

// 敌人贴图。文件名来自 ENEMY_DEF[type].asset（graphics/enemy/<asset>.png）；都 512×512 填满画布 → 同款绘制。
static sf::Texture enemyTex[ENEMY_TYPES];
static bool        hasEnemyTex[ENEMY_TYPES] = {};

// 干员贴图：_avatar 头像（部署卡）/ _fig 立绘（左侧信息面板）/ _model Q 版（地图上）/ _hit 弹道（远程开火特效）。全部前缀 = OP_DEF[op_id].asset。
static sf::Texture opAvatarTex[OP_COUNTS];    // 部署卡头像 operator/<asset>_avatar.png（256² 方图，直接填满卡片）
static sf::Texture opFigTex[OP_COUNTS];
static sf::Texture opModelTex[OP_COUNTS];
static sf::Texture opHitTex[OP_COUNTS];      // 弹道贴图 effect/<asset>_hit.png（近战干员没有，留空）
static bool hasOpAvatar[OP_COUNTS] = {};
static bool hasOpFig[OP_COUNTS]   = {};
static bool hasOpModel[OP_COUNTS] = {};
static bool hasOpHit[OP_COUNTS]   = {};
static sf::IntRect figBBox[OP_COUNTS];   // 每个 _fig 里人物的非透明包围盒（左侧信息面板按它定位立绘）

// 技能 UI 贴图：技能图标（一员一个，graphics/skill/<asset>_skill.png）+ 技力(SP)条 + 就绪标记。
static sf::Texture skillTex[OP_COUNTS];
static bool        hasSkillTex[OP_COUNTS] = {};
static sf::Texture spBackTex, spFillTex;                 // 技力条：空条 / 满条
static bool        hasSpBack = false, hasSpFill = false;
static sf::Texture readyTex;        // 就绪：头顶标记 graphics/ui/skill_ready.png
static sf::Texture readyIconTex;    // 就绪：技能图标下方 graphics/ui/skill_ready_icon.png
static bool        hasReadyTex = false, hasReadyIconTex = false;


// 根据地形字符返回「叠加色」——半透明，盖在背景图上，让背景氛围透出来。（纯视觉映射，归前端）
static sf::Color tileOverlayColor(char t)
{
    switch (t)
    {
        case '#': return sf::Color(235, 215, 150,  55);  // 道路(可走)：暖色薄雾
        case 'S': return sf::Color(220,  60,  60, 120);  // 出怪口（红门）
        case 'E': return sf::Color( 60, 140, 230, 130);  // 终点（蓝门）
        case 'P': return sf::Color( 90, 150, 230,  70);  // 高台
        default:  return sf::Color( 10,  12,  20, 120);  // 地面 '.'：压暗
    }
}

// 职业主题色（前端）：每个职业一个色，干员的 UI 色全按它的【职业】取——干员数据表里不放任何颜色。
// 下标 = 职业常量 OP_SNIPER / OP_DEFENDER / OP_CASTER。加干员不用碰这里（同职业自动同色）。
static const sf::Color ROLE_COLOR[] = {
    sf::Color( 80, 170, 255),   // OP_SNIPER   狙击：蓝
    sf::Color(240, 200,  60),   // OP_DEFENDER 重装：黄
    sf::Color(200,  90, 230),   // OP_CASTER   术师：紫
    sf::Color(230,  90,  90),   // OP_VANGUARD 先锋：红（占位色，可改）
};
// 某个干员(op_id)的主题色 = 它职业的主题色。
static sf::Color operatorColor(int op_id) { return ROLE_COLOR[OP_DEF[op_id].role]; }

// 职业信息（前端）：也按【职业】取，下标 = 职业常量 OP_SNIPER / OP_DEFENDER / OP_CASTER。
//   ROLE_NAME —— 信息卡右上角显示的职业名（例如「重装干员」）。
//   ROLE_ICON —— 职业图标文件名：graphics/ui/class_<icon>.png，部署卡右上角显示。
// 加干员不用碰这里（同职业自动同名同图标）。
static const int    ROLE_COUNTS  = 4;   // 职业数
static const char*  ROLE_NAME[ROLE_COUNTS] = { "狙击干员", "重装干员", "术师干员", "先锋干员" };
static const char*  ROLE_ICON[ROLE_COUNTS] = { "sniper",   "defender", "caster",   "vanguard" };
static sf::Texture  classTex[ROLE_COUNTS];
static bool         hasClassTex[ROLE_COUNTS] = {};


// ============================================================
//  资源载入
// ============================================================

// 依次尝试几个常见字体路径；找到就能画 HUD 文字。
static bool loadAnyFont()
{
    const char* candidates[] = {
        "assets/font.otf",                                  // 自备（推荐，放一个含中文的 ttf）
        "C:/Windows/Fonts/font.ttf",                        // Windows 微软雅黑（含中文）
        "C:/Windows/Fonts/arial.ttf",                       // Windows 英文
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",  // Linux
        "/System/Library/Fonts/Supplemental/Arial.ttf",     // macOS
    };
    for (const char* p : candidates)
        if (font.openFromFile(p)) return true;
    std::cerr << "[提示] 未找到字体，HUD 文字暂不显示。把任意 .ttf 放到 assets/font.otf 即可。\n";
    return false;
}

// 载入字体 + 美术素材到（本文件的）全局。失败自动兜底。
void loadAssets()
{
    hasFont = loadAnyFont();
    hasLevelTex = levelTex.loadFromFile("graphics/map/main_01-03.png");
    if (!hasLevelTex)
        std::cerr << "[提示] 未找到关卡背景图 graphics/map/main_01-03.png，改用纯色格子。\n";
    for (int type = 0; type < ENEMY_TYPES; type++)   // 逐种加载敌人贴图，缺图兜底色块
    {
        std::string path = std::string("graphics/enemy/") + ENEMY_DEF[type].asset + ".png";
        hasEnemyTex[type] = enemyTex[type].loadFromFile(path);
        if (!hasEnemyTex[type])
            std::cerr << "[提示] 未找到敌人贴图 " << path << "，改用色块。\n";
    }
    hasEscapeTex = escapeTex.loadFromFile("graphics/ui/escape.png");
    if (!hasEscapeTex)
        std::cerr << "[提示] 未找到撤退按钮图标 graphics/ui/escape.png，改用文字「撤」。\n";
    hasHpBack = hpBackTex.loadFromFile("graphics/ui/slider_hp_back.png");
    hasHpFill = hpFillTex.loadFromFile("graphics/ui/slider_hp_fill.png");
    if (!hasHpBack || !hasHpFill)
        std::cerr << "[提示] 未找到血条贴图 graphics/ui/slider_hp_back/fill.png，改用纯色条。\n";
    hasCostTex = costTex.loadFromFile("graphics/ui/img_cost.png");
    if (!hasCostTex)
        std::cerr << "[提示] 未找到费用图标 graphics/ui/img_cost.png，费用只显示数字。\n";
    for (int role = 0; role < ROLE_COUNTS; role++)   // 职业图标，按职业名派生 graphics/ui/class_<icon>.png
    {
        std::string path = std::string("graphics/ui/class_") + ROLE_ICON[role] + ".png";
        hasClassTex[role] = classTex[role].loadFromFile(path);
        if (!hasClassTex[role])
            std::cerr << "[提示] 未找到职业图标 " << path << "，部署卡不显示职业图标。\n";
    }
    // 干员美术全按 OP_DEF[op_id].asset 派生：operator/<asset>_avatar|_fig|_model.png + effect/<asset>_hit.png（弹道）。
    for (int op_id = 0; op_id < OP_COUNTS; op_id++)
    {
        std::string base = std::string("graphics/operator/") + OP_DEF[op_id].asset;
        hasOpAvatar[op_id] = opAvatarTex[op_id].loadFromFile(base + "_avatar.png");   // 部署卡头像
        hasOpFig[op_id]   = opFigTex[op_id].loadFromFile(base + "_fig.png");
        hasOpModel[op_id] = opModelTex[op_id].loadFromFile(base + "_model.png");
        if (!hasOpFig[op_id] || !hasOpModel[op_id])
            std::cerr << "[提示] 干员素材缺失：" << base << "_fig/_model.png\n";
        if (hasOpFig[op_id])   // 扫非透明像素求人物包围盒（降采样，一次性；左侧面板按它定位立绘）
        {
            sf::Image img = opFigTex[op_id].copyToImage();
            sf::Vector2u sz = img.getSize();
            unsigned minX = sz.x, minY = sz.y, maxX = 0, maxY = 0;
            bool any = false;
            for (unsigned yy = 0; yy < sz.y; yy += 4)
                for (unsigned xx = 0; xx < sz.x; xx += 4)
                    if (img.getPixel(sf::Vector2u{xx, yy}).a > 16)
                    {
                        any = true;
                        if (xx < minX) minX = xx;
                        if (xx > maxX) maxX = xx;
                        if (yy < minY) minY = yy;
                        if (yy > maxY) maxY = yy;
                    }
            figBBox[op_id] = any
                ? sf::IntRect({int(minX), int(minY)}, {int(maxX - minX), int(maxY - minY)})
                : sf::IntRect({0, 0}, {int(sz.x), int(sz.y)});
        }
        // 技能图标：graphics/skill/<asset>_skill.png（缺图静默兜底，不刷屏）。
        hasSkillTex[op_id] = skillTex[op_id].loadFromFile(
            std::string("graphics/skill/") + OP_DEF[op_id].asset + "_skill.png");
        // 弹道贴图：只有远程干员(rangeRadius>0)才有 _hit；近战干员不去加载（免得 SFML 报找不到图）。
        if (OP_DEF[op_id].cs.rangeRadius > 0)
        {
            hasOpHit[op_id] = opHitTex[op_id].loadFromFile(
                std::string("graphics/effect/") + OP_DEF[op_id].asset + "_hit.png");
            if (!hasOpHit[op_id])
                std::cerr << "[提示] 远程干员弹道贴图缺失：graphics/effect/" << OP_DEF[op_id].asset << "_hit.png，改用小圆点。\n";
        }
    }
    // 技力条 + 技能就绪标记
    hasSpBack = spBackTex.loadFromFile("graphics/ui/slider_sp_back.png");
    hasSpFill = spFillTex.loadFromFile("graphics/ui/slider_sp_fill.png");
    if (!hasSpBack || !hasSpFill)
        std::cerr << "[提示] 未找到技力条贴图 graphics/ui/slider_sp_back/fill.png，改用纯色条。\n";
    hasReadyTex     = readyTex.loadFromFile("graphics/ui/skill_ready.png");
    hasReadyIconTex = readyIconTex.loadFromFile("graphics/ui/skill_ready_icon.png");
    if (!hasReadyTex || !hasReadyIconTex)
        std::cerr << "[提示] 未找到技能就绪贴图 graphics/ui/skill_ready(_icon).png。\n";
}


// ============================================================
//  基础绘制块
// ============================================================

// 在 (cx, topY) 处画一条血条：空条铺底，满条按 frac(0..1) 从左裁剪。敌人/干员共用。
// 通用条：空条(back)铺满 + 满条(fill)按 frac 从左裁剪；缺图兜底纯色。hp / sp 条共用。
static void drawBar(sf::RenderWindow& win, float cx, float topY, float barW, float barH, float frac,
                    const sf::Texture& backTex, const sf::Texture& fillTex, bool hasBack, bool hasFill,
                    sf::Color fbBg, sf::Color fbFg)
{
    if (frac < 0.f) frac = 0.f;
    if (frac > 1.f) frac = 1.f;
    float left = cx - barW / 2.f;

    if (hasBack && hasFill)
    {
        sf::Sprite back(backTex);                         // 空条（背景）铺满整条
        sf::Vector2u bs = backTex.getSize();
        back.setScale(sf::Vector2f{ barW / float(bs.x), barH / float(bs.y) });
        back.setPosition(sf::Vector2f{ left, topY });
        win.draw(back);

        sf::Sprite fill(fillTex);                         // 满条（前景）按比例从左裁剪
        sf::Vector2u fs = fillTex.getSize();
        int clipW = int(fs.x * frac);
        if (clipW < 1 && frac > 0.f) clipW = 1;
        fill.setTextureRect(sf::IntRect({0, 0}, {clipW, int(fs.y)}));
        fill.setScale(sf::Vector2f{ barW / float(fs.x), barH / float(fs.y) });  // 与空条同缩放→裁多少显多少
        fill.setPosition(sf::Vector2f{ left, topY });
        win.draw(fill);
    }
    else   // 兜底：纯色底 + 纯色条
    {
        sf::RectangleShape bg(sf::Vector2f{barW, barH});
        bg.setPosition(sf::Vector2f{left, topY});
        bg.setFillColor(fbBg);
        win.draw(bg);
        sf::RectangleShape fg(sf::Vector2f{barW * frac, barH});
        fg.setPosition(sf::Vector2f{left, topY});
        fg.setFillColor(fbFg);
        win.draw(fg);
    }
}

// 血条：调用通用条（hp 贴图 + 绿色兜底）。
static void drawHpBar(sf::RenderWindow& win, float cx, float topY, float frac)
{
    drawBar(win, cx, topY, CELL_W * 0.66f, 7.f, frac, hpBackTex, hpFillTex, hasHpBack, hasHpFill,
            sf::Color(40, 40, 48, 220), sf::Color(80, 200, 90));
}


// ============================================================
//  单位绘制（原本是 Enemy::draw / Operator::draw，拆分时搬到前端来）
// ============================================================

// 一个敌人：平滑插值 + 贴图 + 攻击摇晃 + 血条。
static void drawEnemy(sf::RenderWindow& win, const Enemy& e)
{
    if (!e.alive || !e.onField()) return;
    float t = e.step / e.stepTime;   // 0..1：本格走了多少
    if (t > 1.f) t = 1.f;
    sf::Vector2f from   = cellCenter(e.prev);
    sf::Vector2f to     = cellCenter(e.cell);
    sf::Vector2f center = from + (to - from) * t;

    if (e.blocked)   // 被干员挡住：站到干员前方 + 按 id 左右错开，避免和干员/其他敌人糊在一起
    {
        center.x += ((e.id % 3) - 1) * CELL_W * 0.24f;   // -1 / 0 / +1 三档
        center.y += CELL_H * 0.22f;                      // 下移，别盖住干员上半身/血条
    }

    float wobble = (e.atkAnim > 0.f) ? ATK_WOBBLE_DEG * std::sin(3.14159265f * e.atkAnim / ATK_ANIM_TIME) : 0.f;
    if (hasEnemyTex[e.type])
    {
        sf::Sprite spr(enemyTex[e.type]);
        sf::Vector2u ts = enemyTex[e.type].getSize();
        float scale = (CELL_W * 0.95f) / float(ts.x);
        spr.setScale(sf::Vector2f(scale, scale));
        spr.setOrigin(spr.getLocalBounds().size / 2.f);
        spr.setPosition(center);
        spr.setRotation(sf::degrees(wobble));          // 攻击时摇一下
        win.draw(spr);
    }
    else
    {
        float radius = CELL_H * 0.3f;
        sf::CircleShape body(radius);
        body.setOrigin(sf::Vector2f(radius, radius));
        body.setFillColor(ENEMY_DEF[e.type].color);   // 缺图兜底色（数据驱动，见 ENEMY_DEF）
        body.setPosition(center);
        win.draw(body);
    }

    // 血条：画在贴图上方，长度 = 当前血量 / 最大血量
    drawHpBar(win, center.x, center.y - CELL_H * 0.4f, e.hpRatio());
}

// 一个干员：_model 立绘 + 攻击摇晃 + 头顶血条。
static void drawOperator(sf::RenderWindow& win, const Operator& o)
{
    sf::Vector2f center = cellCenter(o.cell);
    float wobble = (o.atkAnim > 0.f) ? ATK_WOBBLE_DEG * std::sin(3.14159265f * o.atkAnim / ATK_ANIM_TIME) : 0.f;
    if (hasOpModel[o.id])
    {
        sf::Sprite m(opModelTex[o.id]);
        sf::Vector2u ts = opModelTex[o.id].getSize();
        float scale = (CELL_H * 1.7f) / float(ts.y);
        m.setScale(sf::Vector2f{scale, scale});
        m.setOrigin(m.getLocalBounds().size / 2.f);
        m.setPosition(center);
        m.setRotation(sf::degrees(wobble));            // 攻击时摇一下
        win.draw(m);
    }
    else
    {
        float s = CELL_H * 0.42f;
        sf::RectangleShape body(sf::Vector2f{s, s});
        body.setOrigin(sf::Vector2f{s / 2.f, s / 2.f});
        body.setFillColor(operatorColor(o.id));
        body.setOutlineThickness(-2.f);
        body.setOutlineColor(sf::Color(20, 22, 30, 220));
        body.setPosition(center);
        win.draw(body);
    }

    // 血条：放在干员格子顶部（在格内，不冒到上一格；仍比敌人血条 0.4 略高，堆叠时错开），夹住不出界
    float barTop = center.y - CELL_H * 0.5f;
    if (barTop < 2.f) barTop = 2.f;
    drawHpBar(win, center.x, barTop, o.hpRatio());

    // 技力(SP)条 + 就绪标记：只对有技能的干员画（sp 条紧贴 hp 条正下方）。
    if (o.skill)
    {
        const float barH = 7.f;
        float spTop = barTop + barH + 2.f;
        float total = o.skill->totalSP;
        float frac  = total > 0.f ? o.skill->currentSP / total : 0.f;
        drawBar(win, center.x, spTop, CELL_W * 0.66f, barH, frac,
                spBackTex, spFillTex, hasSpBack, hasSpFill,
                sf::Color(40, 40, 48, 220), sf::Color(235, 205, 70));   // sp 兜底：黄

        if (o.skill->currentSP >= total && hasReadyTex)                  // 技能就绪 → 头顶（sp 条下方）标记
        {
            sf::Sprite rd(readyTex);
            sf::Vector2u ts = readyTex.getSize();
            float sc = (CELL_W * 0.32f) / float(ts.x);
            rd.setScale(sf::Vector2f{sc, sc});
            rd.setOrigin(rd.getLocalBounds().size / 2.f);
            rd.setPosition(sf::Vector2f{center.x, spTop + barH + rd.getGlobalBounds().size.y * 0.5f + 2.f});
            win.draw(rd);
        }
    }

    // 生效中的增益(buff)：绿色小字「横向居中」排在干员脚下；标签多了就整行等比缩小，保证不出格子。
    if (hasFont && !o.buffs.empty())
    {
        // 第一趟：把每个非空标签的 Text 建好、累加总宽（含标签间距）。
        std::vector<sf::Text> tags;
        const float gap = 6.f;                              // 标签之间的间距（缩放前）
        float totalW = 0.f;
        for (const auto& b : o.buffs)
        {
            if (!b->label || b->label[0] == '\0') continue; // 空标签不显示
            std::string s = b->label;
            sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), 13);
            t.setStyle(sf::Text::Bold);
            t.setFillColor(sf::Color(105, 225, 120));       // 固定绿色
            t.setOutlineThickness(1.5f);
            t.setOutlineColor(sf::Color(0, 0, 0, 200));     // 细黑描边，杂背景上也看得清
            totalW += t.getLocalBounds().size.x;
            tags.push_back(std::move(t));
        }
        if (!tags.empty())
        {
            totalW += gap * float(tags.size() - 1);         // 补上标签间距
            float maxW  = CELL_W * 0.94f;                   // 留一点边距，别贴到格子边
            float scale = (totalW > maxW) ? maxW / totalW : 1.f;   // 太宽就整体缩小，保证不出格
            float footY = center.y + CELL_H * 0.44f;        // 干员脚下（按格子锚定，与头顶血条对称）
            float x     = center.x - (totalW * scale) / 2.f;       // 从左端起，使整行水平居中
            for (auto& t : tags)
            {
                sf::FloatRect bb = t.getLocalBounds();
                t.setOrigin(sf::Vector2f{bb.position.x, bb.position.y + bb.size.y / 2.f});  // 锚点=左边缘、竖直居中
                t.setScale(sf::Vector2f{scale, scale});
                t.setPosition(sf::Vector2f{x, footY});
                win.draw(t);
                x += (bb.size.x + gap) * scale;             // 前进一个（缩放后的）标签宽 + 间距
            }
        }
    }
}


// ============================================================
//  场景 / UI 绘制（原本是 Game::drawXxx，拆分时搬到前端、改成读 const Game&）
// ============================================================

static void drawMap(sf::RenderWindow& win)
{
    // 第 1 层：底（背景图 or 深色）
    if (hasLevelTex)
    {
        sf::Sprite bg(levelTex);
        bg.setTextureRect(sf::IntRect({MAP_CROP_X, MAP_CROP_Y}, {MAP_CROP_W, MAP_CROP_H}));  // 只取地板那块
        bg.setScale(sf::Vector2f(float(BOARD_W) / MAP_CROP_W, float(BOARD_H) / MAP_CROP_H));  // 铺满棋盘
        bg.setPosition(sf::Vector2f(0.f, 0.f));
        win.draw(bg);

        sf::RectangleShape dim(sf::Vector2f{float(BOARD_W), float(BOARD_H)});  // 轻微压暗
        dim.setFillColor(sf::Color(0, 0, 0, 60));
        win.draw(dim);
    }
    else
    {
        sf::RectangleShape base(sf::Vector2f{float(BOARD_W), float(BOARD_H)});
        base.setFillColor(sf::Color(30, 34, 44));
        win.draw(base);
    }

    // 第 2 层：真实逻辑网格（半透明地形色 + 白色细边框）
    for (int r = 0; r < GRID_H; ++r)
        for (int c = 0; c < GRID_W; ++c)
        {
            sf::RectangleShape cell(sf::Vector2f(CELL_W, CELL_H));
            cell.setPosition(sf::Vector2f(c * CELL_W, r * CELL_H));
            cell.setFillColor(tileOverlayColor(map[r][c]));
            cell.setOutlineThickness(-1.f);
            cell.setOutlineColor(sf::Color(255, 255, 255, 50));
            win.draw(cell);
        }
}

// 右侧信息栏：标题 + 操作提示（部署费用/生命已搬到别处）。
static void drawHud(sf::RenderWindow& win)
{
    if (!hasFont) return;
    float hx = float(BOARD_W) + 12.f;
    auto line = [&](float y, const std::string& s, sf::Color col, unsigned size = 16) {
        sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), size);
        t.setFillColor(col);
        t.setPosition(sf::Vector2f(hx, y));
        win.draw(t);
    };
    line(8,  "明日方舟",  sf::Color::White, 22);
    line(32, "Arknights", sf::Color(200, 205, 215), 15);
    line(52,  "· 点干员卡 → 选中",       sf::Color(185, 190, 200), 15);
    line(74,  "· 点格子 → 部署",         sf::Color(185, 190, 200), 15);
    line(95,  "   重装→地面 / 远程→高台", sf::Color(140, 145, 155), 13);
    line(122, "· 点场上干员 → 撤退按钮",  sf::Color(185, 190, 200), 15);
    line(144, "   再点按钮确认撤退",       sf::Color(140, 145, 155), 13);
    line(166, "· 点右下技能图标 → 放技能", sf::Color(185, 190, 200), 15);
    line(187, "   技力满(图标变亮)才可放",  sf::Color(140, 145, 155), 13);
}

// 正上方中间：进度（已清/总数）+ 剩余生命（叠在棋盘顶部，垫半透明底条便于看清）。
static void drawTopStatus(sf::RenderWindow& win, const Game& g)
{
    if (!hasFont) return;
    int killed = g.enemiesTotal - g.remainingEnemies;
    std::string s = "进度 " + std::to_string(killed) + "/" + std::to_string(g.enemiesTotal)
                  + "    生命 " + std::to_string(g.life);
    sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), 20);
    t.setStyle(sf::Text::Bold);
    t.setFillColor(g.life > 1 ? sf::Color(235, 235, 240) : sf::Color(245, 90, 90));

    sf::FloatRect b = t.getLocalBounds();
    float cx = float(BOARD_W + HUD_W) / 2.f, cy = 18.f;
    t.setOrigin(sf::Vector2f{b.position.x + b.size.x / 2.f, b.position.y + b.size.y / 2.f});
    t.setPosition(sf::Vector2f{cx, cy});

    sf::RectangleShape bg(sf::Vector2f{b.size.x + 28.f, b.size.y + 12.f});
    bg.setOrigin(bg.getSize() / 2.f);
    bg.setPosition(sf::Vector2f{cx, cy});
    bg.setFillColor(sf::Color(0, 0, 0, 130));
    win.draw(bg);
    win.draw(t);
}

// 淡淡地把被点选干员的攻击范围格子高亮出来（画在单位之下）。
static void drawSelectedRange(sf::RenderWindow& win, const Game& g)
{
    const Operator* op = g.selectedOperator();
    if (!op) return;
    int rad = op->cs.rangeRadius;
    sf::Color col = operatorColor(op->id);
    for (int r = op->cell.row - rad; r <= op->cell.row + rad; ++r)
        for (int c = op->cell.col - rad; c <= op->cell.col + rad; ++c)
        {
            if (r < 0 || r >= GRID_H || c < 0 || c >= GRID_W) continue;
            sf::RectangleShape cell(sf::Vector2f{CELL_W, CELL_H});
            cell.setPosition(sf::Vector2f{c * CELL_W, r * CELL_H});
            cell.setFillColor(sf::Color(col.r, col.g, col.b, 55));      // 淡填充
            cell.setOutlineThickness(-1.f);
            cell.setOutlineColor(sf::Color(col.r, col.g, col.b, 120));
            win.draw(cell);
        }
}

// 被点选干员的信息小卡：名称 / 当前血量 / 攻击 / 防御 / 攻击类型（画在单位之上）。
// 点选干员时，屏幕左侧浮出立绘的一竖条 + 信息块叠在其上（仿 ref.png 左侧面板）。
static void drawSelectedInfo(sf::RenderWindow& win, const Game& g)
{
    const Operator* op = g.selectedOperator();
    if (!op) return;

    const float x = 18.f, y = float(BOARD_H) - 264.f;   // 信息块贴地图区左下
    const int   role  = OP_DEF[op->id].role;
    sf::Color   roleC = operatorColor(op->id);

    // 1) 立绘：按人物包围盒定位（头顶对齐屏幕顶、水平居中、等比缩放），上下边缘 alpha 渐隐融入背景。
    if (hasOpFig[op->id])
    {
        sf::IntRect  bb  = figBBox[op->id];
        sf::Vector2u tsz = opFigTex[op->id].getSize();
        float cx   = float(bb.position.x) + float(bb.size.x) / 2.f;   // 人物水平中心
        float topY = float(bb.position.y);                           // 人物头顶
        float pw   = float(bb.size.x);                               // 人物宽

        const float dispW = 300.f, fillRatio = 0.92f;                // 人物宽占显示框比例（越大人物越大）
        float sc    = dispW * fillRatio / pw;                        // 等比缩放
        float cropW = dispW / sc;
        float x0 = cx - cropW / 2.f;                                 // 水平以人物中心居中
        float y0 = topY - 8.f / sc; if (y0 < 0.f) y0 = 0.f;          // 头顶对齐（留一点余量）
        float cropH = float(tsz.y) - y0;                            // 头顶到图底
        float dispH = cropH * sc;
        if (dispH > float(BOARD_H)) { dispH = float(BOARD_H); cropH = dispH / sc; }

        // 带纹理的 VertexArray，纵向 4 行让上下边缘 alpha 渐隐（主体不透明）。
        const float fadeTop = 40.f, fadeBot = 70.f;
        float rowY[4] = { 0.f, fadeTop, dispH - fadeBot, dispH };
        int   rowA[4] = { 0,   255,     255,             0     };
        sf::VertexArray va(sf::PrimitiveType::TriangleStrip, 8);
        for (int i = 0; i < 4; ++i)
        {
            float py = rowY[i];
            float ty = y0 + py / sc;
            sf::Color col(255, 255, 255, static_cast<std::uint8_t>(rowA[i]));
            va[i * 2 + 0] = sf::Vertex{ sf::Vector2f{0.f,   py}, col, sf::Vector2f{x0,         ty} };
            va[i * 2 + 1] = sf::Vertex{ sf::Vector2f{dispW, py}, col, sf::Vector2f{x0 + cropW, ty} };
        }
        sf::RenderStates st; st.texture = &opFigTex[op->id];
        win.draw(va, st);
    }
    if (!hasFont) return;

    // 2) 信息块（带黑描边，叠在立绘上也看得清）；text 返回文字宽，方便名字后接图标。
    auto text = [&](const std::string& s, float tx, float ty, unsigned size, sf::Color c, bool bold) -> float {
        sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), size);
        t.setFillColor(c);
        if (bold) t.setStyle(sf::Text::Bold);
        t.setOutlineThickness(2.f);
        t.setOutlineColor(sf::Color(0, 0, 0, 210));
        t.setPosition(sf::Vector2f{tx, ty});
        win.draw(t);
        return t.getLocalBounds().size.x;
    };

    // 名字（大）+ 名字右边的职业图标
    float nameW = text(std::string(op->name), x, y, 30, sf::Color::White, true);
    if (hasClassTex[role])
    {
        sf::Sprite ci(classTex[role]);
        sf::Vector2u cs = classTex[role].getSize();
        float sc = 30.f / float(std::max(cs.x, cs.y));
        ci.setScale(sf::Vector2f{sc, sc});
        ci.setPosition(sf::Vector2f{ x + nameW + 10.f, y + 6.f });
        win.draw(ci);
    }

    text(ROLE_NAME[role], x, y + 42, 16, roleC, true);
    text("攻击 " + std::to_string(op->cs.atk), x, y + 72, 15, sf::Color(245, 220, 175), false);
    text("防御 " + std::to_string(op->cs.def), x, y + 94, 15, sf::Color(190, 215, 240), false);
    text("法抗 " + std::to_string(int(op->cs.resist * 100)) + "%   阻挡 " + std::to_string(op->blockCount),
         x, y + 116, 15, sf::Color(210, 205, 225), false);
    text("生命 " + std::to_string(op->hp) + "/" + std::to_string(op->maxHp), x, y + 148, 14, sf::Color(190, 235, 190), false);
    drawBar(win, x + 95.f, y + 174.f, 190.f, 10.f, op->hpRatio(), hpBackTex, hpFillTex, hasHpBack, hasHpFill,
            sf::Color(40, 40, 48, 220), sf::Color(80, 200, 90));

    if (op->skill)
    {
        text("技能 " + std::string(op->skill->name), x, y + 198, 16, sf::Color(255, 230, 140), true);
        text(std::string(op->skill->autoTrigger ? "自动触发" : "手动触发") + "   充能 "
             + std::to_string(int(op->skill->totalSP)) + " 秒", x, y + 224, 14, sf::Color(200, 210, 225), false);
    }
}

// 画出所有飞行中的弹体：箭矢随方向旋转、法球直接飞（缺图兜底小圆点）。
static void drawProjectiles(sf::RenderWindow& win, const Game& g)
{
    for (const Projectile& p : g.projectiles)
    {
        float k = (p.dur > 0.f) ? p.t / p.dur : 1.f;
        if (k > 1.f) k = 1.f;
        sf::Vector2f pos = p.from + (p.to - p.from) * k;

        if (!hasOpHit[p.opId])   // 没有该干员的 _hit 贴图 → 退化成一个职业色小圆点
        {
            sf::CircleShape dot(4.f);
            dot.setOrigin(sf::Vector2f{4.f, 4.f});
            dot.setPosition(pos);
            dot.setFillColor(operatorColor(p.opId));
            win.draw(dot);
            continue;
        }
        bool spin = OP_DEF[p.opId].spin;             // 该干员的弹道是否转向（箭矢转、法球不转）
        sf::Sprite spr(opHitTex[p.opId]);
        sf::Vector2u ts = opHitTex[p.opId].getSize();
        float target = spin ? CELL_W * 0.55f : CELL_W * 0.5f;
        float scale = target / float(std::max(ts.x, ts.y));
        spr.setScale(sf::Vector2f{scale, scale});
        spr.setOrigin(spr.getLocalBounds().size / 2.f);
        spr.setPosition(pos);
        if (spin)   // 箭矢型弹道：转向飞行方向
        {
            float ang = std::atan2(p.to.y - p.from.y, p.to.x - p.from.x) * 180.f / 3.14159265f;
            spr.setRotation(sf::degrees(ang + SNIPER_ARROW_BASE_DEG));
        }
        win.draw(spr);
    }
}

// 技能触发时冒出的飘字（美术前的占位特效）：从干员上方向上飘 + 淡出，一律金色描边。
// 文字来自后端 FloatText.text（= 技能的 fxText）；颜色/动画都在这里定，Skill 类不掺显示。
static void drawFloatTexts(sf::RenderWindow& win, const Game& g)
{
    if (!hasFont) return;
    for (const FloatText& f : g.floatTexts)
    {
        float frac = (f.dur > 0.f) ? f.t / f.dur : 1.f;      // 0→1 生命进度
        if (frac > 1.f) frac = 1.f;
        float   y = f.pos.y - CELL_H * 0.30f - frac * 34.f;  // 从干员上方起，随时间上飘
        std::uint8_t a = std::uint8_t(255.f * (1.f - frac)); // 越接近消失越透明

        sf::Text t(font, sf::String::fromUtf8(f.text.begin(), f.text.end()), 26);
        t.setStyle(sf::Text::Bold);
        t.setFillColor(sf::Color(255, 210, 70, a));          // 固定金色
        t.setOutlineThickness(2.f);
        t.setOutlineColor(sf::Color(0, 0, 0, a));
        sf::FloatRect b = t.getLocalBounds();
        t.setOrigin(sf::Vector2f{b.position.x + b.size.x / 2.f, b.position.y + b.size.y / 2.f});
        t.setPosition(sf::Vector2f{f.pos.x, y});
        win.draw(t);
    }
}

// 点了场上干员后，在它头顶画一个「撤退」按钮（escape 图标 + 白框，表示可点）。
static void drawRetreatButton(sf::RenderWindow& win, const Game& g)
{
    if (g.retreat.row < 0) return;
    sf::FloatRect r = retreatButtonRect(g.retreat);
    sf::Vector2f  c{ r.position.x + r.size.x / 2.f, r.position.y + r.size.y / 2.f };

    sf::RectangleShape frame(r.size);         // 白框底，突出「可点击」
    frame.setPosition(r.position);
    frame.setFillColor(sf::Color(20, 22, 28, 235));
    frame.setOutlineThickness(-2.f);
    frame.setOutlineColor(sf::Color(255, 255, 255, 220));
    win.draw(frame);

    if (hasEscapeTex)
    {
        sf::Sprite ic(escapeTex);
        sf::Vector2u ts = escapeTex.getSize();
        float scale = (r.size.x * 0.9f) / float(ts.x);
        ic.setScale(sf::Vector2f{scale, scale});
        ic.setOrigin(ic.getLocalBounds().size / 2.f);
        ic.setPosition(c);
        win.draw(ic);
    }
    else if (hasFont)
    {
        std::string s = "撤";
        sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), 24);
        t.setStyle(sf::Text::Bold);
        t.setFillColor(sf::Color(235, 90, 90));
        sf::FloatRect b = t.getLocalBounds();
        t.setOrigin(b.position + b.size / 2.f);
        t.setPosition(c);
        win.draw(t);
    }
}

// 点选干员且它有技能时，在干员右下画技能图标：没好=压暗+上方显示 sp 数字；好了=正常亮+下方 READY 图标。
static void drawSkillButton(sf::RenderWindow& win, const Game& g)
{
    if (g.retreat.row < 0) return;
    const Operator* op = g.selectedOperator();
    if (!op || !op->skill) return;
    sf::FloatRect r = skillButtonRect(g.retreat);
    sf::Vector2f  c{ r.position.x + r.size.x / 2.f, r.position.y + r.size.y / 2.f };
    bool ready = op->skill->currentSP >= op->skill->totalSP;

    if (hasSkillTex[op->id])
    {
        sf::Sprite ic(skillTex[op->id]);
        sf::Vector2u ts = skillTex[op->id].getSize();
        float sc = r.size.x / float(std::max(ts.x, ts.y));
        ic.setScale(sf::Vector2f{sc, sc});
        ic.setOrigin(ic.getLocalBounds().size / 2.f);
        ic.setPosition(c);
        ic.setColor(ready ? sf::Color(255, 255, 255) : sf::Color(110, 110, 120, 235));  // 没好压暗
        win.draw(ic);
    }
    else   // 缺图兜底：方块
    {
        sf::RectangleShape box(r.size);
        box.setPosition(r.position);
        box.setFillColor(ready ? operatorColor(op->id) : sf::Color(70, 70, 80, 230));
        box.setOutlineThickness(-2.f);
        box.setOutlineColor(sf::Color(255, 255, 255, 200));
        win.draw(box);
    }

    if (ready && hasReadyIconTex)   // 好了：图标下方 READY
    {
        sf::Sprite ri(readyIconTex);
        sf::Vector2u ts = readyIconTex.getSize();
        float sc = (r.size.x * 0.95f) / float(ts.x);
        ri.setScale(sf::Vector2f{sc, sc});
        ri.setOrigin(sf::Vector2f{ri.getLocalBounds().size.x / 2.f, 0.f});
        ri.setPosition(sf::Vector2f{c.x, r.position.y + r.size.y + 2.f});
        win.draw(ri);
    }
    else if (!ready && hasFont)   // 没好：倒计时数字覆盖在技能图标中央（黑描边保证在图标上可读）
    {
        std::string s = std::to_string(int(op->skill->currentSP)) + "/" + std::to_string(int(op->skill->totalSP));
        sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), 16);
        t.setStyle(sf::Text::Bold);
        t.setFillColor(sf::Color(255, 240, 150));
        t.setOutlineThickness(2.f);
        t.setOutlineColor(sf::Color(0, 0, 0, 205));
        sf::FloatRect b = t.getLocalBounds();
        t.setOrigin(b.position + b.size / 2.f);
        t.setPosition(c);
        win.draw(t);
    }
}

// 明日方舟式底部部署栏：一排干员头像卡（_fig 立绘），高亮选中的那张；右下角显示 DP。
static void drawDeployPanel(sf::RenderWindow& win, const Game& g)
{
    sf::RectangleShape bar(sf::Vector2f{float(BOARD_W + HUD_W), float(DEPLOY_H)});
    bar.setPosition(sf::Vector2f{0.f, float(BOARD_H)});
    bar.setFillColor(sf::Color(22, 26, 34));
    win.draw(bar);

    for (int op_id = 0; op_id < OP_COUNTS; op_id++)
    {
        sf::FloatRect r = deployCardRect(op_id);
        bool  sel     = (g.selectedId == op_id);
        bool  afford  = (g.dp >= Operator::costOf(op_id));
        bool  onField = g.isOpDeployed(op_id);       // 已经有一个在场
        float cd      = g.opCooldown[op_id];           // 再部署冷却剩余秒数
        bool  atCap   = int(g.operators.size()) >= g.maxDeployed;   // 场上干员已满员
        bool  enabled = !onField && cd <= 0.f && afford && !atCap;

        sf::RectangleShape card(r.size);
        card.setPosition(r.position);
        card.setFillColor(sf::Color(45, 52, 66));
        win.draw(card);

        if (hasOpAvatar[op_id])   // 头像（_avatar 256² 方图，直接等比填满方形卡片，各卡天然对齐）
        {
            sf::Sprite   av(opAvatarTex[op_id]);
            sf::Vector2u ts = opAvatarTex[op_id].getSize();
            av.setScale(sf::Vector2f{ r.size.x / float(ts.x), r.size.y / float(ts.y) });
            av.setPosition(r.position);
            if (!enabled) av.setColor(sf::Color(110, 110, 110));  // 不可部署时压暗
            win.draw(av);
        }

        sf::RectangleShape accent(sf::Vector2f{r.size.x, 5.f});    // 顶部职业色
        accent.setPosition(r.position);
        accent.setFillColor(operatorColor(op_id));
        win.draw(accent);

        sf::RectangleShape frame(r.size);                          // 选中描边
        frame.setPosition(r.position);
        frame.setFillColor(sf::Color::Transparent);
        frame.setOutlineThickness(sel ? -3.f : -1.f);
        frame.setOutlineColor(sel ? sf::Color::White : sf::Color(90, 100, 120));
        win.draw(frame);

        // 已在场 / 冷却中：盖一层暗幕，再叠状态字（冷却=倒计时秒数，在场=「已部署」）
        if (onField || cd > 0.f)
        {
            sf::RectangleShape ov(r.size);
            ov.setPosition(r.position);
            ov.setFillColor(sf::Color(0, 0, 0, 120));
            win.draw(ov);
        }
        if (hasFont && cd > 0.f)
        {
            std::string s = std::to_string(int(std::ceil(cd)));
            sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), 30);
            t.setStyle(sf::Text::Bold);
            t.setFillColor(sf::Color::White);
            sf::FloatRect b = t.getLocalBounds();
            t.setOrigin(b.position + b.size / 2.f);
            t.setPosition(sf::Vector2f{r.position.x + r.size.x / 2.f, r.position.y + r.size.y / 2.f});
            win.draw(t);
        }
        else if (hasFont && onField)
        {
            std::string s = "已部署";
            sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), 14);
            t.setFillColor(sf::Color(190, 255, 190));
            sf::FloatRect b = t.getLocalBounds();
            t.setOrigin(b.position + b.size / 2.f);
            t.setPosition(sf::Vector2f{r.position.x + r.size.x / 2.f, r.position.y + r.size.y / 2.f});
            win.draw(t);
        }

        int role = OP_DEF[op_id].role;                             // 右上角职业图标（按干员职业派生，同职业同图标）
        if (hasClassTex[role])
        {
            const float box = 22.f;
            sf::Sprite ic(classTex[role]);
            sf::Vector2u ts = classTex[role].getSize();
            float sc = box / float(std::max(ts.x, ts.y));          // 保持比例缩进小方框
            ic.setScale(sf::Vector2f{sc, sc});
            ic.setPosition(sf::Vector2f{r.position.x + r.size.x - box - 3.f, r.position.y + 3.f});
            win.draw(ic);
        }

        if (hasFont)
        {
            sf::RectangleShape costBg(sf::Vector2f{28.f, 20.f});   // 左上角费用
            costBg.setPosition(sf::Vector2f{r.position.x + 2.f, r.position.y + 6.f});
            costBg.setFillColor(sf::Color(0, 0, 0, 150));
            win.draw(costBg);

            std::string cs = std::to_string(Operator::costOf(op_id));
            sf::Text tc(font, sf::String::fromUtf8(cs.begin(), cs.end()), 16);
            tc.setStyle(sf::Text::Bold);
            tc.setFillColor(afford ? sf::Color(255, 215, 80) : sf::Color(160, 160, 160));
            tc.setPosition(sf::Vector2f{r.position.x + 6.f, r.position.y + 5.f});
            win.draw(tc);

            sf::RectangleShape nameBg(sf::Vector2f{r.size.x, 20.f});  // 底部名字条
            nameBg.setPosition(sf::Vector2f{r.position.x, r.position.y + r.size.y - 20.f});
            nameBg.setFillColor(sf::Color(0, 0, 0, 150));
            win.draw(nameBg);

            std::string nm = Operator::nameOf(op_id);
            sf::Text tn(font, sf::String::fromUtf8(nm.begin(), nm.end()), 14);
            tn.setFillColor(sf::Color::White);
            tn.setPosition(sf::Vector2f{r.position.x + 6.f, r.position.y + r.size.y - 21.f});
            win.draw(tn);
        }
    }

    // 右下角：部署费用数字 + 费用图标（cost）
    float iconSize = 44.f;
    float iconX = float(BOARD_W + HUD_W) - 12.f - iconSize;
    float iconY = float(BOARD_H) + (float(DEPLOY_H) - iconSize) / 2.f;
    float midY  = float(BOARD_H) + float(DEPLOY_H) / 2.f;
    if (hasCostTex)
    {
        sf::Sprite ic(costTex);
        sf::Vector2u ts = costTex.getSize();
        ic.setScale(sf::Vector2f{iconSize / float(ts.x), iconSize / float(ts.y)});
        ic.setPosition(sf::Vector2f{iconX, iconY});
        win.draw(ic);
    }
    if (hasFont)
    {
        std::string s = std::to_string(g.dp);
        sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), 30);
        t.setStyle(sf::Text::Bold);
        t.setFillColor(sf::Color(255, 215, 80));
        sf::FloatRect b = t.getLocalBounds();
        t.setOrigin(sf::Vector2f{b.position.x + b.size.x, b.position.y + b.size.y / 2.f});  // 右-中对齐
        t.setPosition(sf::Vector2f{iconX - 8.f, midY});
        win.draw(t);
    }

    // 费用统计正下方：剩余可部署干员数（满员=0 标红）
    if (hasFont)
    {
        int remain = g.maxDeployed - int(g.operators.size());
        if (remain < 0) remain = 0;
        std::string s = "可部署 " + std::to_string(remain);
        sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), 15);
        t.setFillColor(remain == 0 ? sf::Color(245, 90, 90) : sf::Color(205, 210, 220));
        sf::FloatRect b = t.getLocalBounds();
        t.setOrigin(sf::Vector2f{b.position.x + b.size.x, b.position.y});           // 右对齐
        t.setPosition(sf::Vector2f{float(BOARD_W + HUD_W) - 12.f, iconY + iconSize + 1.f});  // 费用图标正下方
        win.draw(t);
    }
}

// 游戏结束：半透明幕布 + 居中的「胜利/失败」提示。
static void drawGameOver(sf::RenderWindow& win, const Game& g)
{
    float W = float(BOARD_W + HUD_W), H = float(BOARD_H + DEPLOY_H);   // 逻辑尺寸（不用像素）
    sf::RectangleShape veil(sf::Vector2f{W, H});
    veil.setFillColor(sf::Color(0, 0, 0, 160));
    win.draw(veil);

    if (!hasFont) return;
    auto centered = [&](const std::string& s, unsigned size, sf::Color col, float cy) {
        sf::Text t(font, sf::String::fromUtf8(s.begin(), s.end()), size);
        t.setFillColor(col);
        t.setStyle(sf::Text::Bold);
        sf::FloatRect b = t.getLocalBounds();
        t.setOrigin(b.position + b.size / 2.f);
        t.setPosition(sf::Vector2f(W / 2.f, cy));
        win.draw(t);
    };
    float midY = H / 2.f;
    if (g.victory)
    {
        centered("游戏胜利！", 52, sf::Color(90, 220, 130), midY - 20.f);
        centered("敌人已清空", 22, sf::Color(210, 210, 210), midY + 30.f);
    }
    else
    {
        centered("游戏失败！", 52, sf::Color(235, 80, 80), midY - 20.f);
        centered("生命值归零", 22, sf::Color(210, 210, 210), midY + 30.f);
    }
}


// 来袭预警：每波出怪前 LEAD 秒，在地图上闪动该波的行进路线（红折线 + 从起点跑到终点的亮点）。纯图元直绘。
static void drawWavePreviews(sf::RenderWindow& win, const Game& g)
{
    const float LEAD  = 2.5f;    // 提前多少秒预警（可调）
    const float BLINK = 3.0f;    // 闪动频率
    const float RUNHZ = 1.2f;    // 跑动头每秒扫完几趟
    auto thickLine = [&](sf::Vector2f a, sf::Vector2f b, float thick, sf::Color c) {   // 用旋转矩形画粗线段
        sf::Vector2f d = b - a; float len = std::hypot(d.x, d.y);
        sf::RectangleShape r(sf::Vector2f{len, thick});
        r.setOrigin(sf::Vector2f{0.f, thick / 2.f});
        r.setPosition(a);
        r.setRotation(sf::degrees(std::atan2(d.y, d.x) * 180.f / 3.14159265f));
        r.setFillColor(c);
        win.draw(r);
    };
    for (const SpawnGroup& grp : SCHEDULE)
    {
        if (g.elapsed < grp.startTime - LEAD || g.elapsed >= grp.startTime) continue;   // 只在提前窗口内
        const std::vector<Cell>& cells = routePath(grp.route);
        if (cells.size() < 2) continue;
        std::vector<sf::Vector2f> pts;                       // 格 → 像素中心
        for (Cell c : cells) pts.push_back(cellCenter(c));

        float blink = 0.55f + 0.45f * std::sin(g.elapsed * BLINK * 6.2831853f);   // ~0.1..1
        std::uint8_t a = std::uint8_t(200.f * blink);
        for (size_t i = 0; i + 1 < pts.size(); ++i)          // 整条路线：脉动红折线
            thickLine(pts[i], pts[i + 1], 2.5f, sf::Color(230, 40, 40, a));

        int nseg = int(pts.size()) - 1;                       // 跑动头：沿路线 S→E 循环
        float tt  = std::fmod(g.elapsed * RUNHZ, 1.f) * float(nseg);
        int   seg = std::min(int(tt), nseg - 1);
        sf::Vector2f head = pts[seg] + (pts[seg + 1] - pts[seg]) * (tt - float(seg));
        sf::CircleShape dot(5.f);
        dot.setOrigin(sf::Vector2f{5.f, 5.f});
        dot.setPosition(head);
        dot.setFillColor(sf::Color(255, 90, 90));
        win.draw(dot);
    }
}


// ============================================================
//  总入口：按图层顺序把整帧画出来（原 Game::draw）
// ============================================================
void render(sf::RenderWindow& win, const Game& g)
{
    drawMap(win);
    drawWavePreviews(win, g);                          // 来袭预警：出怪前闪动路线（画在地面、单位之下）
    drawSelectedRange(win, g);                         // 被点选干员的攻击范围（淡，在单位之下）
    for (const Operator& o : g.operators) drawOperator(win, o);
    for (const Enemy&    e : g.enemies)   drawEnemy(win, e);
    drawProjectiles(win, g);                           // 飞行中的弹体（在单位之上、UI 之下）
    drawSelectedInfo(win, g);                          // 被点选干员的信息小卡（在单位之上）
    drawRetreatButton(win, g);                         // 撤退按钮浮在干员左上
    drawSkillButton(win, g);                           // 技能图标浮在干员右下
    drawFloatTexts(win, g);                            // 技能触发飘字（+C/+H，浮在最上层）
    drawTopStatus(win, g);                             // 正上方中间：进度 + 生命
    drawHud(win);
    drawDeployPanel(win, g);
    if (g.gameOver) drawGameOver(win, g);
}


// 让固定逻辑视图(view)在窗口里保持宽高比：多出来的边留黑边(letterbox)，而不是拉伸变形。
void applyLetterbox(sf::View& view, sf::Vector2u winSize)
{
    float windowRatio = float(winSize.x) / float(winSize.y);
    float viewRatio   = float(BOARD_W + HUD_W) / float(BOARD_H + DEPLOY_H);
    float sx = 1.f, sy = 1.f, px = 0.f, py = 0.f;
    if (windowRatio >= viewRatio) { sx = viewRatio / windowRatio; px = (1.f - sx) / 2.f; }  // 窗口偏宽→左右黑边
    else                          { sy = windowRatio / viewRatio; py = (1.f - sy) / 2.f; }  // 窗口偏高→上下黑边
    view.setViewport(sf::FloatRect({px, py}, {sx, sy}));
}
