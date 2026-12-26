#pragma once

// jumps the level enter animations to their end state, call before anything resets those nodes
void finishEnterAnimations(PlayLayer* playLayer);

// this class should have zero members, since all that happens is the vtable gets replaced with this one
// if we need members use the bytes in m_tColor or something
class CCTransitionPlayLayer : public cocos2d::CCTransitionFade {
public:
    virtual void onEnter() override;
    virtual void onExit() override;
    virtual void draw() override;
    // virtual void visit() override { kmGLPushMatrix(); this->transform(); this->draw(); kmGLPopMatrix(); }
    virtual void update(float dt) override;

    // slides the parts of a level page off screen, or back in when entering
    static void animatePage(cocos2d::CCScene* scene, float duration, bool entering);
    bool walkInPlayer(PlayerObject* player, IconType gamemode); // returns true if the player was walked out
    void createWalkInAnimation(PlayerObject* player, float distance, cocos2d::CCActionInterval** moveRightAction);
};

// the reverse, from a level back to its page. same rule: zero members
class CCTransitionPlayLayerExit : public CCTransitionPlayLayer {
public:
    static bool supports(cocos2d::CCScene* scene);

    void onEnter() override;
    void update(float dt) override;
    void draw() override;
};
