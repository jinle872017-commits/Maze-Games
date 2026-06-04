#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <ctype.h>
#include <string.h>
#include <time.h>

#define MAX_ROW 60          // 🎯 安全大升級：防止第三關地圖膨脹擠爆記憶體
#define MAX_COL 60          // 🎯 安全大升級
#define MAX_HP 100
#define MAX_ITEMS 10
#define MAX_MONSTERS 8 

// 地圖元素符號
#define TILE_EMPTY ' '
#define TILE_WALL '#'       
#define TILE_OBSTACLE '*'   
#define TILE_PLAYER 'P'
#define TILE_ITEM '$'       
#define TILE_EXIT '@'       

typedef enum {
    STATE_MENU,
    STATE_GAME,
    STATE_EXIT
} GameState;

typedef enum {
    MODE_EASY = 1,    
    MODE_MEDIUM = 2,      
    MODE_HARD = 3        
} GameMode;

typedef enum {
    WIN_KILL_MONSTER,       
    WIN_ROUND_LIMIT,        
    WIN_FIND_EXIT           
} WinCondition;

typedef struct {
    int type;        
    char name[60];   
} Item;

typedef struct {
    int row, col;
    int hp;
    int attack;
    Item inventory[MAX_ITEMS]; 
    int item_count;            
} Player;

typedef struct {
    char name_char;  
    int row, col;
    int originRow, originCol;
    int hp;
    int max_hp; 
    bool alive;
} Monster;

typedef struct {
    int current_level;      
    GameMode mode;          
    WinCondition win_type;  
    int round_limit;        
    
    int map_row;            
    int map_col;            
    char map[MAX_ROW][MAX_COL + 1]; 
    
    int base_monster_hp;    
    int monster_count;      
    
    Player player;
    Monster monsters[MAX_MONSTERS]; 
    bool running;
} GameData;

// 全域變數宣告在最上面，確保所有函式都認得它
GameData gData;

void fight(Player *p, int mIdx);

void respawnOneItem() {
    int placed = 0;
    int attempts = 0; 
    while (!placed && attempts < 100) {
        attempts++;
        int r = rand() % (gData.map_row - 2) + 1;
        int c = rand() % (gData.map_col - 2) + 1;
        
        bool occupied = false;
        if (r == gData.player.row && c == gData.player.col) occupied = true;
        for (int i = 0; i < gData.monster_count; i++) {
            if (gData.monsters[i].alive && r == gData.monsters[i].row && c == gData.monsters[i].col) {
                occupied = true;
            }
        }
        
        if (gData.map[r][c] == TILE_EMPTY && !occupied && gData.map[r][c] != TILE_EXIT) {
            gData.map[r][c] = TILE_ITEM;
            placed = 1;
        }
    }
}

void ensurePathTo(int targetRow, int targetCol) {
    bool visited[MAX_ROW][MAX_COL] = {false};
    int qRow[MAX_ROW * MAX_COL];
    int qCol[MAX_ROW * MAX_COL];
    int head = 0, tail = 0;

    qRow[tail] = 1;
    qCol[tail] = 1;
    tail++;
    visited[1][1] = true;

    int dr[] = {-1, 1, 0, 0};
    int dc[] = {0, 0, -1, 1};

    while (head < tail) {
        int r = qRow[head];
        int c = qCol[head];
        head++;

        for (int i = 0; i < 4; i++) {
            int nr = r + dr[i];
            int nc = c + dc[i];

            if (nr >= 0 && nr < gData.map_row && nc >= 0 && nc < gData.map_col) {
                if (!visited[nr][nc] && gData.map[nr][nc] != TILE_WALL && gData.map[nr][nc] != TILE_OBSTACLE) {
                    visited[nr][nc] = true;
                    qRow[tail] = nr;
                    qCol[tail] = nc;
                    tail++;
                }
            }
        }
    }

    if (!visited[targetRow][targetCol]) {
        int curR = targetRow;
        int curC = targetCol;
        while ((curR != 1 || curC != 1) && !visited[curR][curC]) {
            if (gData.map[curR][curC] == TILE_OBSTACLE) {
                gData.map[curR][curC] = TILE_EMPTY;
            }
            if (curR > 1) curR--;
            else if (curR < 1) curR++;
            if (curC > 1) curC--;
            else if (curC < 1) curC++;
        }
        if (gData.map[curR][curC] == TILE_OBSTACLE) {
            gData.map[curR][curC] = TILE_EMPTY;
        }
    }
}

void saveGame() {
    FILE *fp = fopen("savegame.dat", "wb");
    if (fp == NULL) {
        printf("\n[錯誤] 無法建立存檔檔案！\n");
        return;
    }
    fwrite(&gData, sizeof(GameData), 1, fp);
    fclose(fp);
    printf("\n💾 [系統] 遊戲進度已成功存檔！\n");
}

int loadGame() {
    FILE *fp = fopen("savegame.dat", "rb");
    if (fp == NULL) {
        printf("\n[通知] 找不到任何歷史存檔。\n");
        return 0; 
    }
    size_t read_bytes = fread(&gData, sizeof(GameData), 1, fp);
    fclose(fp);
    if (read_bytes == 1) {
        printf("\n📂 [系統] 成功載入進度！\n");
        return 1; 
    }
    return 0;
}

bool allMonstersDead() {
    for (int i = 0; i < gData.monster_count; i++) {
        if (gData.monsters[i].alive) return false;
    }
    return true;
}

void initMap() {
    int base_row = 10; 
    int base_col = 22;
    double obstacle_density = 0.08; 
    gData.base_monster_hp = 50;

    // 🎯 修正處：第三關怪物數量依難度 1, 2, 3 分別調整為 2, 3, 4 隻
    if (gData.current_level == 3) {
        if (gData.mode == MODE_EASY)   gData.monster_count = 2; 
        if (gData.mode == MODE_MEDIUM) gData.monster_count = 3; 
        if (gData.mode == MODE_HARD)   gData.monster_count = 4; 
    } else {
        gData.monster_count = 1; 
    }

    int effects_to_draw = (int)gData.mode;
    int active_effects[3] = {0};
    int drawn = 0;
    while (drawn < effects_to_draw && drawn < 3) {
        int r = rand() % 3;
        if (active_effects[r] == 0) {
            active_effects[r] = 1;
            drawn++;
        }
    }

    printf("\n🎲 ====== [難度環境效果抽取結果] ======\n");
    if (active_effects[0]) {
        gData.base_monster_hp += 20;
        printf("⚠️ [抽中效果] 💥 遠古詛咒：怪物基礎血量暴增 20 HP！\n");
    }
    if (active_effects[1]) {
        obstacle_density += 0.08;
        printf("⚠️ [抽中效果] 🛑 地磁擾動：迷宮星號障礙物密度大幅增加！\n");
    }
    if (active_effects[2]) {
        base_row += 3;
        base_col += 6;
        printf("⚠️ [抽中效果] 🗺️ 空間扭曲：地圖整體長寬邊界向外擴張！\n");
    }
    if (drawn == 0) printf("✨ 風平浪靜：沒有抽中任何額外負面環境效果。\n");
    printf("=========================================\n");

    switch (gData.current_level) {
        case 1: gData.win_type = WIN_KILL_MONSTER; gData.round_limit = 0; break;
        case 2: gData.win_type = WIN_ROUND_LIMIT;  gData.round_limit = 40; break; 
        case 3: gData.win_type = WIN_FIND_EXIT;    gData.round_limit = 0; break;
    }

    gData.map_row = base_row;
    gData.map_col = base_col;

    for (int i = 0; i < gData.map_row; i++) {
        for (int j = 0; j < gData.map_col; j++) {
            if (i == 0 || i == gData.map_row - 1 || j == 0 || j == gData.map_col - 1) {
                gData.map[i][j] = TILE_WALL;
            } else {
                double rand_val = (double)rand() / RAND_MAX;
                gData.map[i][j] = (rand_val < obstacle_density) ? TILE_OBSTACLE : TILE_EMPTY;
            }
        }
        gData.map[i][gData.map_col] = '\0'; 
    }

    gData.player.row = 1;
    gData.player.col = 1;
    gData.map[1][1] = TILE_EMPTY; 

    if (gData.win_type == WIN_FIND_EXIT) {
        gData.map[gData.map_row - 2][gData.map_col - 2] = TILE_EXIT;
    }

    respawnOneItem();
    respawnOneItem();
    respawnOneItem();

    for (int i = 0; i < gData.monster_count; i++) {
        gData.monsters[i].name_char = 'A' + i; 
        
        int m_row, m_col;
        if (gData.current_level == 3) {
            int attempts = 0;
            do {
                m_row = rand() % (gData.map_row - 3) + 2;
                m_col = rand() % (gData.map_col - 5) + 4;
                attempts++;
            } while ((gData.map[m_row][m_col] == TILE_WALL || 
                      gData.map[m_row][m_col] == TILE_OBSTACLE || 
                      gData.map[m_row][m_col] == TILE_EXIT ||
                      (m_row == 1 && m_col == 1)) && attempts < 100);
        } else {
            m_row = gData.map_row - 2;
            m_col = gData.map_col - 3;
        }

        gData.monsters[i].row = m_row;
        gData.monsters[i].col = m_col;
        gData.monsters[i].originRow = m_row;
        gData.monsters[i].originCol = m_col;
        gData.monsters[i].hp = gData.base_monster_hp;
        gData.monsters[i].max_hp = gData.base_monster_hp;
        gData.monsters[i].alive = true;
    }

    for (int i = 0; i < gData.map_row; i++) {
        for (int j = 0; j < gData.map_col; j++) {
            if (gData.map[i][j] == TILE_ITEM || gData.map[i][j] == TILE_EXIT) {
                ensurePathTo(i, j);
            }
        }
    }
    for (int i = 0; i < gData.monster_count; i++) {
        ensurePathTo(gData.monsters[i].row, gData.monsters[i].col);
    }
}

void pickupItem(Player *p) {
    if (gData.map[p->row][p->col] == TILE_ITEM) {
        if (p->item_count >= MAX_ITEMS) {
            printf("\n[背包提示] 背包已滿，無法撿起道具！\n");
            return;
        }
        int r_type = rand() % 3 + 1;
        Item newItem;
        newItem.type = r_type;
        if (r_type == 1) strncpy(newItem.name, "醫療包 (遭遇戰中自動回血)", 59);
        else if (r_type == 2) strncpy(newItem.name, "武器 (對怪物造成 35 點傷害)", 59);
        else if (r_type == 3) strncpy(newItem.name, "防具 (免除攻擊且能進行盾擊)", 59);
        newItem.name[59] = '\0';

        p->inventory[p->item_count] = newItem;
        p->item_count++;
        printf("\n🎁 [撿取成功] 獲得道具：%s！已收入背包。\n", newItem.name);
        
        gData.map[p->row][p->col] = TILE_EMPTY; 
        respawnOneItem(); 
        
        for (int i = 0; i < gData.map_row; i++) {
            for (int j = 0; j < gData.map_col; j++) {
                if (gData.map[i][j] == TILE_ITEM) ensurePathTo(i, j);
            }
        }
    }
}

void triggerRandomDrop() {
    if (gData.player.item_count < MAX_ITEMS) {
        Item bonus = {3, ""};
        strncpy(bonus.name, "防具 (免除攻擊且能進行盾擊)", 59);
        bonus.name[59] = '\0';
        gData.player.inventory[gData.player.item_count] = bonus;
        gData.player.item_count++;
        printf("\n✨ [戰利品] 成功擊殺怪物！獲得額外『防具』獎勵！\n");
    }
}

void fight(Player *p, int mIdx) {
    Monster *m = &gData.monsters[mIdx];
    if (!m->alive) return;

    printf("\n⚔️ [進入戰鬥] 與怪物 [%c] 爆發衝突！開始結算道具...\n", m->name_char);

    bool has_weapon = false;
    bool has_armor = false;

    for (int i = 0; i < p->item_count; i++) {
        if (p->inventory[i].type == 2) { 
            printf("⚔️ [武器觸發] 拔出『武器』揮砍！對怪物 [%c] 造成 35 點傷害！\n", m->name_char);
            m->hp -= 35; 
            has_weapon = true;
            for (int j = i; j < p->item_count - 1; j++) p->inventory[j] = p->inventory[j+1];
            p->item_count--;
            break; 
        }
    }

    if (m->hp <= 0) {
        if (gData.current_level == 3) {
            m->hp = m->max_hp;
            m->row = m->originRow;
            m->col = m->originCol;
            m->alive = true; 
            printf("\n🔮 [擊殺逼退] 你成功打散了怪物 [%c]！它已強制退回【出生點 (%d, %d)】滿血復活！\n", m->name_char, m->originRow, m->originCol);
        } else {
            m->alive = false;
            printf("🎉 成功擊殺怪物 [%c]！它徹底倒下死亡，威脅解除！\n", m->name_char);
            triggerRandomDrop();
        }
        return; 
    }

    for (int i = 0; i < p->item_count; i++) {
        if (p->inventory[i].type == 3) { 
            printf("🛡️ [防具觸發] 展開『防具』！格擋了怪物 [%c] 的反撲，免除傷害！\n", m->name_char);
            has_armor = true;
            for (int j = i; j < p->item_count - 1; j++) p->inventory[j] = p->inventory[j+1];
            p->item_count--;
            break;
        }
    }

    if (!has_armor) {
        p->hp -= 20;
        printf("💀 [玩家受傷] 受到怪物 [%c] 狂暴撕咬！承受 20 點傷害！ (剩餘 HP: %d)\n", m->name_char, p->hp);
        
        if (p->hp <= 40) {
            for (int i = 0; i < p->item_count; i++) {
                if (p->inventory[i].type == 1) { 
                    p->hp += 25;
                    if (p->hp > MAX_HP) p->hp = MAX_HP;
                    printf("🧪 [緊急醫療] 自動消耗『醫療包』，HP +25！(目前 HP: %d)\n", p->hp);
                    for (int j = i; j < p->item_count - 1; j++) p->inventory[j] = p->inventory[j+1];
                    p->item_count--;
                    break;
                }
            }
        }
    }

    if (!has_weapon && !has_armor) {
        printf("❌ [攻擊無效] 手無寸鐵！完全無法對怪物 [%c] 造成傷害！\n", m->name_char);
    } else if (!has_weapon && has_armor) {
        printf("👊 [盾擊反擊] 用盾牌猛砸，對怪物 [%c] 造成 25 點盾擊傷害！\n", m->name_char);
        m->hp -= p->attack; 

        if (m->hp <= 0) {
            if (gData.current_level == 3) {
                m->hp = m->max_hp;
                m->row = m->originRow;
                m->col = m->originCol;
                m->alive = true;
                printf("\n🔮 [盾擊逼退] 怪物 [%c] 被你用防具砸爛！退回【出生點 (%d, %d)】重新復活！\n", m->name_char, m->originRow, m->originCol);
            } else {
                m->alive = false;
                printf("🎉 成功利用盾擊砸扁了怪物 [%c]！\n", m->name_char);
                triggerRandomDrop();
            }
            return;
        }
    }

    printf("💥 [戰鬥結果] 怪物 [%c] 未被擊殺，目前剩餘 HP: %d\n", m->name_char, m->hp);
}

bool playerCanMove(int r, int c) {
    if (gData.map[r][c] == TILE_WALL || gData.map[r][c] == TILE_OBSTACLE) return false;
    for (int i = 0; i < gData.monster_count; i++) {
        if (gData.monsters[i].alive && r == gData.monsters[i].row && c == gData.monsters[i].col) {
            return false;
        }
    }
    return true;
}

bool monsterCanMove(int r, int c) {
    return gData.map[r][c] != TILE_WALL && 
           gData.map[r][c] != TILE_OBSTACLE && 
           gData.map[r][c] != TILE_ITEM && 
           gData.map[r][c] != TILE_EXIT;
}

int movePlayer(Player *p, char cmd) {
    int nr = p->row;
    int nc = p->col;
    switch (toupper((unsigned char)cmd)) {
        case 'W': nr--; break;
        case 'S': nr++; break;
        case 'A': nc--; break;
        case 'D': nc++; break;
        default: return 0;
    }

    if (playerCanMove(nr, nc)) {
        p->row = nr;
        p->col = nc;
        pickupItem(p);
        return 1;
    } else {
        for (int i = 0; i < gData.monster_count; i++) {
            if (gData.monsters[i].alive && nr == gData.monsters[i].row && nc == gData.monsters[i].col) {
                fight(p, i);
                return 0; 
            }
        }
    }
    return 0;
}

bool canSee(Player p, Monster m) {
    if (!m.alive) return false;
    if (p.row == m.row) {
        int start = (p.col < m.col ? p.col : m.col);
        int end = (p.col > m.col ? p.col : m.col);
        for (int i = start + 1; i < end; i++) {
            if (gData.map[p.row][i] == TILE_OBSTACLE) return false;
        }
        return true;
    }
    if (p.col == m.col) {
        int start = (p.row < m.row ? p.row : m.row);
        int end = (p.row > m.row ? p.row : m.row);
        for (int i = start + 1; i < end; i++) {
            if (gData.map[i][p.col] == TILE_OBSTACLE) return false;
        }
        return true;
    }
    return false;
}

void chase(Player *p, int mIdx) {
    Monster *m = &gData.monsters[mIdx];
    if (!m->alive) return;

    int next_r = m->row;
    int next_c = m->col;

    if (m->row == p->row) {
        if (m->col < p->col) next_c++; else next_c--;
    } else if (m->col == p->col) {
        if (m->row < p->row) next_r++; else next_r--;
    }

    if (!monsterCanMove(next_r, next_c)) {
        next_r = m->row; next_c = m->col;
        if (m->row < p->row && monsterCanMove(m->row + 1, m->col)) next_r++;
        else if (m->row > p->row && monsterCanMove(m->row - 1, m->col)) next_r--;
        else if (m->col < p->col && monsterCanMove(m->row, m->col + 1)) next_c++;
        else if (m->col > p->col && monsterCanMove(m->row, m->col - 1)) next_c--;
    }

    if (next_r == p->row && next_c == p->col) {
        fight(p, mIdx);
    } else {
        m->row = next_r; m->col = next_c;
    }
}

void mimic(Player *p, int mIdx, char cmd) {
    Monster *m = &gData.monsters[mIdx];
    if (!m->alive) return;

    int nr = m->row; int nc = m->col;
    switch (toupper((unsigned char)cmd)) {
        case 'W': nr--; break;
        case 'S': nr++; break;
        case 'A': nc--; break;
        case 'D': nc++; break;
    }

    if (nr == p->row && nc == p->col) {
        fight(p, mIdx); return; 
    }

    if (monsterCanMove(nr, nc)) {
        m->row = nr; m->col = nc;
    } else {
        int alt_r = m->row; int alt_c = m->col;
        if (m->row < p->row && monsterCanMove(m->row + 1, m->col)) alt_r++;
        else if (m->row > p->row && monsterCanMove(m->row - 1, m->col)) alt_r--;
        else if (m->col < p->col && monsterCanMove(m->row, m->col + 1)) alt_c++;
        else if (m->col > p->col && monsterCanMove(m->row, m->col - 1)) alt_c--;
        
        if (alt_r == p->row && alt_c == p->col) {
            fight(p, mIdx); return;
        }
        m->row = alt_r; m->col = alt_c;
    }
}

void printMap(Player p) {
    char temp[MAX_ROW][MAX_COL + 1];
    memset(temp, 0, sizeof(temp)); 

    for (int i = 0; i < gData.map_row; i++) {
        for (int j = 0; j < gData.map_col; j++) {
            temp[i][j] = gData.map[i][j];
        }
        temp[i][gData.map_col] = '\0'; 
    }

    for (int i = 0; i < gData.monster_count; i++) {
        if (gData.monsters[i].alive) {
            int mr = gData.monsters[i].row;
            int mc = gData.monsters[i].col;
            if (mr >= 0 && mr < gData.map_row && mc >= 0 && mc < gData.map_col) {
                temp[mr][mc] = gData.monsters[i].name_char;
            }
        }
    }

    temp[p.row][p.col] = TILE_PLAYER;

    printf("\n===== AI Maze Game [第 %d 關] =====\n", gData.current_level);
    if (gData.win_type == WIN_KILL_MONSTER) {
        printf("🎯【通關條件】: 擊殺前方唯一的怪物！\n");
    } else if (gData.win_type == WIN_ROUND_LIMIT) {
        printf("⏳【通關條件】: 剩餘：%d 回合，請在此回合內徹底擊殺怪物！\n", gData.round_limit);
    } else if (gData.win_type == WIN_FIND_EXIT) {
        printf("🏃【通關條件】: 終點逃脫！繞開 %d 隻字母怪，衝往右下角出口 '@'！\n", gData.monster_count);
    }
    
    // 修正%s格式化警告
    printf("🎒【背包道具】: ");
    if (p.item_count == 0) {
        printf("空空如也 ❌");
    } else {
        for (int i = 0; i < p.item_count; i++) printf("[%d] %s  ", i + 1, p.inventory[i].name);
    }
    printf("\n--------------------------------------------------------------\n");

    for (int i = 0; i < gData.map_row; i++) {
        printf("%s\n", temp[i]);
    }
    printf("--------------------------------------------------------------\n");
    
    printf("❤️ 玩家 HP: %d/%d |\n📊 [迷宮怪物血量雷達] 📊:\n", p.hp, MAX_HP);
    for (int i = 0; i < gData.monster_count; i++) {
        if (gData.monsters[i].alive) {
            printf("  ➡️ 怪物 [%c]: HP = %3d (位置: %2d,%2d) ", gData.monsters[i].name_char, gData.monsters[i].hp, gData.monsters[i].row, gData.monsters[i].col);
        } else {
            printf("  ➡️ 怪物 [%c]: HP =   0 (狀態: 🔴 已徹底擊殺) ", gData.monsters[i].name_char);
        }
        if ((i + 1) % 2 == 0) printf("\n");
    }
    printf("\n");
}

void showMenu() {
    printf("\n====================\n");
    printf("   AI Maze Game\n");
    printf("====================\n");
    printf("1. 新增遊戲 (選擇難度 1-3)\n");
    printf("2. 繼續遊戲 (讀取上次存檔進度)\n");
    printf("3. 遊戲說明\n");
    printf("4. 離開遊戲\n");
    printf("====================\n");
    printf("請選擇: ");
}

void playGame() {
    char input[100];
    while (gData.player.hp > 0 && gData.running) {
        printMap(gData.player);

        printf("\n請輸入移動方向 (W/A/S/D，或 P 開啟選單): ");
        if (scanf("%99s", input) != 1) break;
        while (getchar() != '\n'); 

        char first_cmd = toupper((unsigned char)input[0]);
        if (first_cmd == 'P') {
            saveGame(); 
            printf("\n1. 繼續遊戲 | 2. 回到主選單。 請選擇: ");
            char post; scanf(" %c", &post); while (getchar() != '\n');
            if (post == '2') { gData.running = false; return; }
            continue; 
        }

        bool valid_input = true;
        for (int i = 0; input[i] != '\0'; i++) {
            char current = toupper((unsigned char)input[i]);
            if (current != first_cmd || (current != 'W' && current != 'A' && current != 'S' && current != 'D')) {
                valid_input = false; break;
            }
        }
        if (!valid_input) {
            printf("\n⚠️ [輸入錯誤] 只能輸入單一方向字元連打（如 sss）！\n");
            continue;
        }

        // 1️⃣ 玩家回合
        for (int i = 0; input[i] != '\0'; i++) {
            int moved = movePlayer(&gData.player, input[i]);
            if (moved && gData.win_type == WIN_ROUND_LIMIT) gData.round_limit--;
            if (allMonstersDead() && gData.win_type != WIN_FIND_EXIT) break;
            if (!moved) break; 
        }

        if (gData.player.hp <= 0) {
            printf("\n💀 你的生命值歸零了。 GAME OVER\n"); break;
        }
        if (gData.win_type == WIN_ROUND_LIMIT && gData.round_limit <= 0 && !allMonstersDead()) {
            printf("\n💀 回合限制已到，未能在時間內擊殺目標！ GAME OVER\n"); break;
        }

        // 2️⃣ 判定玩家是否通關
        bool level_cleared = false;
        if (gData.win_type == WIN_KILL_MONSTER || gData.win_type == WIN_ROUND_LIMIT) {
            if (allMonstersDead()) level_cleared = true;
        } else if (gData.win_type == WIN_FIND_EXIT) {
            if (gData.player.row == gData.map_row - 2 && gData.player.col == gData.map_col - 2) {
                printf("\n🏆🎉 恭喜！成功突破重圍抵達出口 '@'！大獲全勝！ 🎉🏆\n");
                gData.running = false; break;
            }
        }

        if (level_cleared) {
            if (gData.current_level < 3) {
                gData.current_level++;
                printf("\n🌟 [恭喜通關] 即將為您刷新第 %d 關地圖！\n", gData.current_level);
                initMap();
            } else {
                printf("\n🏆 恭喜破關！\n");
                gData.running = false; break;
            }
        } else {
            // 3️⃣ 怪物行動
            for (int i = 0; i < gData.monster_count; i++) {
                if (gData.monsters[i].alive) {
                    if (canSee(gData.player, gData.monsters[i])) {
                        printf("\n🚨 警告: 怪物 [%c] 盯上你了！\n", gData.monsters[i].name_char);
                        chase(&gData.player, i);
                    } else {
                        mimic(&gData.player, i, first_cmd);
                    }
                    if (gData.player.hp <= 0) break;
                }
            }
            
            if (gData.player.hp <= 0) {
                printf("\n💀 你的生命值歸零了。 GAME OVER\n"); break;
            }

            if (allMonstersDead() && gData.win_type != WIN_FIND_EXIT) {
                if (gData.current_level < 3) {
                    gData.current_level++;
                    printf("\n🌟 [恭喜通關] 即將為您刷新第 %d 關地圖！\n", gData.current_level);
                    initMap();
                } else {
                    printf("\n🏆 恭喜破關！\n");
                    gData.running = false; break;
                }
            }
        }
    }
}

int main() {
    srand((unsigned int)time(NULL)); 
    GameState state = STATE_MENU;
    char choice;

    while (state != STATE_EXIT) {
        if (state == STATE_MENU) {
            showMenu();
            if (scanf(" %c", &choice) != 1) break;
            while (getchar() != '\n'); 

            if (choice == '1') {
                printf("\n請選擇遊戲難度級別 (1-3): ");
                int m_choice;
                if (scanf("%d", &m_choice) != 1) m_choice = 1;
                if (m_choice < 1 || m_choice > 3) m_choice = 1;
                while (getchar() != '\n'); 

                gData.current_level = 1;
                gData.mode = (GameMode)m_choice;
                gData.player.hp = 100;
                gData.player.attack = 25; 
                gData.player.item_count = 0;
                gData.running = true;

                initMap();
                state = STATE_GAME;
            }
            else if (choice == '2') {
                if (loadGame()) state = STATE_GAME;
            }
            else if (choice == '3') {
                printf("\n[操作與關卡守則]\n");
                printf("1. 難度 1-3 會隨機渲染不同的環境干擾效果。\n");
                printf("2. 採取『真・回合制』，玩家按一次 Enter 移動完後，怪物全體只動 1 格。\n");
                printf("3. 第三關將召喚 2 / 3 / 4 隻字母怪（依難度遞增），每隻出生點都不同。\n"); // 🎯 這裡說明文字同步改好了！
                printf("4. 在第三關打死牠們，牠們會『精確回出生點滿血復活』，請利用空檔找出口 '@'！\n");
            }
            else if (choice == '4') {
                state = STATE_EXIT;
            }
        }
        else if (state == STATE_GAME) {
            playGame();
            
            do {
                printf("\n返回主選單？ (y/n): ");
                if (scanf(" %c", &choice) != 1) choice = 'N';
                while (getchar() != '\n'); 
                
                choice = toupper((unsigned char)choice); 
                if (choice != 'Y' && choice != 'N') {
                    printf("⚠️ [輸入錯誤] 請只能輸入 Y 或 N！\n");
                }
            } while (choice != 'Y' && choice != 'N');

            state = (choice == 'Y') ? STATE_MENU : STATE_EXIT;
        }
    }

    printf("\n離開遊戲，專題期末一切順利！\n");
    return 0; 
}