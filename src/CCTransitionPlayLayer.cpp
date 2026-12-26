#include "CCTransitionPlayLayer.hpp"

// forces actions to run even though they're technically not the active scene
// "running" is cocos speak for currently active and visible
void setFakeIsRunningRecursive(cocos2d::CCNode* node, bool isRunning) {
    node->m_bRunning = isRunning;
    for (auto child : node->getChildrenExt()) {
        setFakeIsRunningRecursive(child, isRunning);
    }
}

namespace status { class Manager : public cocos2d::CCNode {}; } // megahack status
class LevelLayer : public cocos2d::CCNode {}; // gdguesser level page
class ModSettingsPopup : public cocos2d::CCNode {}; // geode settings popup
class ListCarouselLayer : public cocos2d::CCNode {};

constexpr int ENTER_ACTION_TAG = 0x534c45;

static void runEnterAction(cocos2d::CCNode* node, cocos2d::CCAction* action) {
    action->setTag(ENTER_ACTION_TAG);
    node->runAction(action);
}

// the enter actions are relative, so left running over a level reset they offset and rotate what was just reset
void finishEnterAnimations(PlayLayer* playLayer) {
    auto nodes = static_cast<cocos2d::CCArray*>(playLayer->getUserObject("entering"_spr));
    if (!nodes) return;

    for (auto node : geode::cocos::CCArrayExt<cocos2d::CCNode>(nodes)) {
        while (auto action = static_cast<cocos2d::CCActionInterval*>(node->getActionByTag(ENTER_ACTION_TAG))) {
            action->step(0.f); // the first step only starts the clock
            action->step(action->getDuration());
            node->stopAction(action);
        }
    }

    playLayer->setUserObject("entering"_spr, nullptr);
}

// Level Info Backgrounds already shows the level's background and ground, so those stay on screen
// and the page is drawn on top of the level instead. needs the page to animate away
static cocos2d::CCNode* getPageWithBackground(cocos2d::CCScene* scene) {
    if (!geode::Mod::get()->getSettingValue<bool>("animate-out-level-page")) return nullptr;

    for (auto layer : scene->getChildrenExt()) {
        if (layer->getChildByID("alphalaneous.level_info_backgrounds/scroll-bg")) return layer;
    }
    return nullptr;
}

void CCTransitionPlayLayer::onEnter() {
    CCScene::onEnter();

    if (geode::Mod::get()->getSettingValue<bool>("override-length")) {
        m_fDuration = 1.f;
    }

#ifdef NDEBUG
    cocos2d::CCTouchDispatcher::get()->setDispatchEvents(false);
#else
    cocos2d::CCTouchDispatcher::get()->setDispatchEvents(true);
#endif

    auto fakeChildren = cocos2d::CCArray::createWithCapacity(2);
    fakeChildren->addObject(m_pOutScene);
    fakeChildren->addObject(m_pInScene);
    this->setUserObject("geode.devtools/extra-children", fakeChildren);

    // something like a music preview mod can start the level song during the transition, keep it silent until the level starts
    FMODAudioEngine::get()->m_backgroundMusicChannel->setPaused(true);

    m_pOutScene->onExitTransitionDidStart();
    m_pInScene->resumeSchedulerAndActions(); // call instead of onEnter
    setFakeIsRunningRecursive(m_pInScene, true);

    auto playLayer = m_pInScene->getChildByType<PlayLayer>(0);
    playLayer->setVisible(true);

    bool isPlayer2Running = playLayer->m_player2->isRunning();
    setFakeIsRunningRecursive(playLayer->m_player2, true);

    auto rewindBackground = playLayer->getChildByID("undefined0.rewind/bg-gradient");
    if (rewindBackground) rewindBackground->setVisible(false);

    auto pageWithBackground = getPageWithBackground(m_pOutScene);
    if (pageWithBackground) {
        for (auto node : {
            pageWithBackground->getChildByID("alphalaneous.level_info_backgrounds/scroll-bg"),
            pageWithBackground->getChildByID("background"),
            static_cast<cocos2d::CCNode*>(pageWithBackground->getChildByType<cocos2d::CCLayerGradient>(0))
        }) {
            if (node) node->setVisible(false);
        }
    }

    // m_pInScene animations below (playlayer)
    auto winSize = cocos2d::CCDirector::get()->getWinSize();

    if (!pageWithBackground) {
        playLayer->m_background->setBlendFunc({ GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA });
        playLayer->m_background->setOpacity(0);
        playLayer->m_background->runAction(cocos2d::CCSequence::createWithTwoActions(
            cocos2d::CCDelayTime::create(m_fDuration * .5f),
            cocos2d::CCFadeIn::create(m_fDuration * .5f)
        ));

        playLayer->m_groundLayer->setPositionY(playLayer->m_groundLayer->getPositionY() - 120.f);
        playLayer->m_groundLayer->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCMoveBy::create(m_fDuration, { 0.f, 120.f })));
    }

    playLayer->m_groundLayer2->setPositionY(playLayer->m_groundLayer2->getPositionY() + 120.f);
    playLayer->m_groundLayer2->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCMoveBy::create(m_fDuration, { 0.f, -120.f })));

    if (playLayer->m_middleground) {
        auto mgSprites = cocos2d::CCArray::create();
        mgSprites->addObjectsFromArray(playLayer->m_middleground->m_mg1BatchNode->getChildren());
        mgSprites->addObjectsFromArray(playLayer->m_middleground->m_mg2BatchNode->getChildren());
        for (auto sprite : geode::cocos::CCArrayExt<cocos2d::CCSprite>(mgSprites)) {
            sprite->setOpacity(0);
            sprite->setPositionX(sprite->getPositionX() + 500.f);
            sprite->runAction(cocos2d::CCFadeIn::create(m_fDuration));
            sprite->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCMoveBy::create(m_fDuration, { -500.f, 0.f })));
        }
    }

    playLayer->m_attemptLabel->setOpacity(0);
    playLayer->m_attemptLabel->runAction(cocos2d::CCFadeIn::create(m_fDuration));

    playLayer->m_uiLayer->setScale(0.f);
    playLayer->m_uiLayer->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(m_fDuration, 1.f)));

    // mh ui isnt in m_uiLayer for whatever reason
    // make sure to copy the animations used for m_uiLayer
    auto megahackUI = playLayer->getChildByType<status::Manager>(0);
    if (megahackUI) {
        megahackUI->setAnchorPoint({ .5f, .5f });
        megahackUI->setPosition(winSize / 2.f);
        megahackUI->setScale(0.f);
        megahackUI->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(m_fDuration, 1.f)));
    }

    // fix positioning because right now it's at 0, 0 with content size 0, 0
    // though this gets reset after the transition finishes
    playLayer->m_uiTriggerUI->setAnchorPoint({ .5f, .5f });
    playLayer->m_uiTriggerUI->setPosition(winSize / 2.f);
    playLayer->m_uiTriggerUI->setContentSize(winSize);
    playLayer->m_uiTriggerUI->setScale(0.f);
    playLayer->m_uiTriggerUI->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(m_fDuration, 1.f)));

    playLayer->m_progressBar->setPositionY(playLayer->m_progressBar->getPositionY() + 30.f);
    playLayer->m_progressBar->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCMoveBy::create(m_fDuration, { 0.f, -30.f })));

    playLayer->m_percentageLabel->setPositionY(playLayer->m_percentageLabel->getPositionY() + 30.f);
    playLayer->m_percentageLabel->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCMoveBy::create(m_fDuration, { 0.f, -30.f })));

    playLayer->m_infoLabel->setPositionX(playLayer->m_infoLabel->getPositionX() - 50.f);
    playLayer->m_infoLabel->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCMoveBy::create(m_fDuration, { 50.f, 0.f })));

    auto origShaderLayerBlendFunc = playLayer->m_shaderLayer->m_sprite->getBlendFunc();
    if (!pageWithBackground) {
        playLayer->m_shaderLayer->m_sprite->setOpacity(0);
        playLayer->m_shaderLayer->m_sprite->runAction(cocos2d::CCFadeIn::create(m_fDuration));
        playLayer->m_shaderLayer->m_sprite->setBlendFunc({ GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA }); // see CCTransitionPlayLayer::draw
    }

    auto startMode = (IconType)playLayer->m_levelSettings->m_startMode;
    if (playLayer->m_startPosObject) startMode = (IconType)playLayer->m_startPosObject->m_startSettings->m_startMode;

    // walkInPlayer returns false if the player shouldn't walk in (likely offscreen already)
    // if (!this->walkInPlayer(playLayer->m_player1, startMode)) {
        // auto origP1Scale = playLayer->m_player1->getScale(); // may not be 1 if the player starts as mini
        // playLayer->m_player1->setScale(0.f);
        // playLayer->m_player1->setRotation(-20.f);
        // playLayer->m_player1->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(m_fDuration, origP1Scale)));
        // playLayer->m_player1->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCRotateTo::create(m_fDuration, 0.f)));
    // }
    // everything that gets an enter action, retained so finishEnterAnimations can't touch a freed node
    auto entering = cocos2d::CCArray::create();
    entering->addObject(playLayer->m_player1);
    entering->addObject(playLayer->m_player2);
    playLayer->setUserObject("entering"_spr, entering);

    this->walkInPlayer(playLayer->m_player1, startMode);

    // if (!this->walkInPlayer(playLayer->m_player2, startMode)) {
    //     auto origP2Scale = playLayer->m_player2->getScale();
    //     playLayer->m_player2->setScale(0.f);
    //     playLayer->m_player2->setRotation(20.f);
    //     playLayer->m_player2->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(m_fDuration, origP2Scale)));
    //     playLayer->m_player2->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCRotateTo::create(m_fDuration, 0.f)));
    // }
    this->walkInPlayer(playLayer->m_player2, startMode);

    // objects
    auto screenWidth = cocos2d::CCDirector::get()->getWinSize().width;
    bool useLegacyEase = geode::Mod::get()->getSettingValue<bool>("legacy-easing");

    for (int i = 0; i < playLayer->m_activeObjectsCount; i++) {
        auto obj = playLayer->m_activeObjects[i];
        if (!obj || !obj->getParent()) continue;

        obj->setPosition(obj->getPosition() + cocos2d::CCPoint{ 50.f, -100.f });

        auto origOpacity = obj->getOpacity();
        obj->setOpacity(0);

        auto origRotationX = obj->getRotationX();
        auto origRotationY = obj->getRotationY();
        obj->setRotationX(origRotationX + 50.f);
        obj->setRotationY(origRotationY + 50.f);

        auto origScaleX = obj->getScaleX();
        auto origScaleY = obj->getScaleY();
        obj->setScaleX(0.f);
        obj->setScaleY(0.f);

        auto percentage = obj->getParent()->convertToWorldSpace(obj->getPosition()).x / screenWidth;

        // use legacy ccbounceout if set, else use just exponential out
        auto createBlockXEase = [useLegacyEase](cocos2d::CCActionInterval* action) -> cocos2d::CCActionInterval* {
            if (useLegacyEase) return cocos2d::CCEaseBounceOut::create(action);
            else return cocos2d::CCEaseSineOut::create(action);
        };

        // half the time is spent animating across the screen, and each object takes half the time to animate to its final pos
        entering->addObject(obj);
        runEnterAction(obj, cocos2d::CCSequence::createWithTwoActions(
            cocos2d::CCDelayTime::create(percentage * .5f * m_fDuration),
            cocos2d::CCSpawn::create(
                createBlockXEase(cocos2d::CCMoveBy::create(.5f * m_fDuration, { -50.f, 0.f })),
                cocos2d::CCEaseExponentialOut::create(cocos2d::CCMoveBy::create(.5f * m_fDuration, { 0.f, 100.f })),
                cocos2d::CCEaseSineOut::create(cocos2d::CCScaleTo::create(.5f * m_fDuration, origScaleX, origScaleY)),
                cocos2d::CCEaseSineOut::create(cocos2d::CCRotateBy::create(.5f * m_fDuration, -50.f, -50.f)),
                cocos2d::CCFadeTo::create(.5f * m_fDuration, origOpacity),
                nullptr
            )
        ));
    }

    // gradients
    for (auto [i, gradient] : geode::cocos::CCDictionaryExt<int, GJGradientLayer>(playLayer->m_gradientLayers)) {
        auto origOpacity = gradient->getOpacity();
        gradient->setOpacity(0);
        gradient->runAction(cocos2d::CCFadeTo::create(m_fDuration, origOpacity));
    }

    // scary shaderlayer stuff
    // if background is included in shaderlayer then force levelinfolayer into it so lens circle works properly
    // this works surprisingly well as long as nobody else touches it
    // keep in mind this is not correct if the z orders are updated
    bool isBackgroundIncluded = !pageWithBackground && playLayer->m_shaderLayer->m_state.m_minBlendingLayer <= 1;
    if (isBackgroundIncluded) {
        playLayer->m_shaderLayer->m_pChildren->addObject(m_pOutScene);
    }

    // this is so it can be scaled around the bottom left corner for the pixelate shader if required
    m_pOutScene->setAnchorPoint({ 0.f, 0.f });
    m_pOutScene->ignoreAnchorPointForPosition(true);
    m_pOutScene->setContentSize(winSize);

    if (geode::Mod::get()->getSettingValue<bool>("animate-out-level-page")) {
        animatePage(m_pOutScene, m_fDuration, false);
    }

    this->runAction(cocos2d::CCSequence::createWithTwoActions(
        cocos2d::CCDelayTime::create(m_fDuration),

        // cleanup
        geode::cocos::CallFuncExt::create([=, this] {
            setFakeIsRunningRecursive(m_pInScene, false);

            // playlayer kind of depends on ui trigger ui to be at 0, 0
            playLayer->m_uiTriggerUI->setPosition({ 0.f, 0.f });
            playLayer->m_uiTriggerUI->setContentSize({ 0.f, 0.f });

            playLayer->m_shaderLayer->m_sprite->setBlendFunc(origShaderLayerBlendFunc);

            // the sprite is only in the scene while a shader is active, otherwise the fade in is still paused -
            // it would play on the first shader, and cocos skips drawing at opacity 0, so the level goes black
            playLayer->m_shaderLayer->m_sprite->stopAllActions();
            playLayer->m_shaderLayer->m_sprite->setOpacity(255);

            // that also means the song may no longer be at the start offset, so make startMusic prepare it again
            playLayer->m_musicPrepared = false;

            CCTransitionScene::finish();
            if (rewindBackground) rewindBackground->setVisible(true);
            if (!isPlayer2Running) setFakeIsRunningRecursive(playLayer->m_player2, false);
            if (isBackgroundIncluded) playLayer->m_shaderLayer->m_pChildren->removeObject(m_pOutScene);
        })
    ));

    playLayer->updateShaderLayer(.01f); // hope nobody cares about losing 0.01s on their fade times
    this->scheduleUpdate();
}

void CCTransitionPlayLayer::update(float dt) {
    auto playLayer = m_pInScene->getChildByType<PlayLayer>(0);
    playLayer->updateShaderLayer(0.f); // we don't want to advance any fade times more than we need to
}

void CCTransitionPlayLayer::draw() {
    auto playLayer = m_pInScene->getChildByType<PlayLayer>(0);

    if (getPageWithBackground(m_pOutScene)) {
        m_pInScene->visit();
        m_pOutScene->visit();
        return;
    }

    // keep in mind we have two of the SAME out scenes drawing - one drawn first, then one put in shaderlayer
    // the one put in shaderlayer will be drawn with the correct scale for the pixelate shader
    m_pOutScene->visit();

    // this is for specifically shaderlayer since the shader doesn't respect the opacity
    // shaderlayer->m_sprite has blend func set to GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA
    glBlendColor(.0f, .0f, .0f, playLayer->m_shaderLayer->m_sprite->getOpacity() / 255.f);
    m_pOutScene->setScaleX(1.f / (playLayer->m_shaderLayer->m_state.m_pixelateTargetX * playLayer->m_shaderLayer->m_scaleFactor));
    m_pOutScene->setScaleY(1.f / (playLayer->m_shaderLayer->m_state.m_pixelateTargetY * playLayer->m_shaderLayer->m_scaleFactor));
    m_pInScene->visit();
    m_pOutScene->setScale(1.f);
    glBlendColor(0.f, 0.f, 0.f, 0.f);
}

void CCTransitionPlayLayer::onExit() {
    CCScene::onExit();

    cocos2d::CCTouchDispatcher::get()->setDispatchEvents(true);
    FMODAudioEngine::get()->m_backgroundMusicChannel->setPaused(false);

    m_pInScene->onEnter();

    cocos2d::CCDirector::get()->willSwitchToScene(m_pInScene);

    m_pOutScene->onExit();
    m_pInScene->onEnterTransitionDidFinish();
}

void CCTransitionPlayLayer::animatePage(cocos2d::CCScene* scene, float duration, bool entering) {
    std::vector<cocos2d::CCNode*> up;
    std::vector<cocos2d::CCNode*> down;
    std::vector<cocos2d::CCNode*> left;
    std::vector<cocos2d::CCNode*> right;
    std::vector<cocos2d::CCNode*> scale;

    auto fixMenuAnchorPoint = [](cocos2d::CCNode* menu, bool setPositionToCenter = true) {
        if (!menu) return;

        std::vector<cocos2d::CCPoint> positions;
        for (int i = 0; i < menu->getChildrenCount(); i++) positions.push_back(menu->convertToWorldSpace(menu->getChildByIndex(i)->getPosition()));

        menu->ignoreAnchorPointForPosition(false);
        menu->setPosition(setPositionToCenter ? cocos2d::CCPoint(cocos2d::CCDirector::get()->getWinSize() / 2.f) : cocos2d::CCPoint{ 0.f, 0.f });

        for (int i = 0; i < menu->getChildrenCount(); i++) menu->getChildByIndex(i)->setPosition(menu->convertToNodeSpace(positions[i]));
    };

    auto levelInfoLayer = scene->getChildByType<LevelInfoLayer>(0);
    if (levelInfoLayer) {
        if (auto node = levelInfoLayer->getChildByID("copy-indicator")) up.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("length-icon")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("downloads-icon")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("orbs-icon")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("likes-icon")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("downloads-label")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("length-label")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("exact-length-label")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("likes-label")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("orbs-label")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("stars-icon")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("stars-label")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("diamond-icon")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("diamond-label")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("coin-icon-1")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("coin-icon-2")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("coin-icon-3")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("custom-songs-widget")) down.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("left-side-menu")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("bottom-left-art")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("bottom-right-art")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("back-menu")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("right-side-menu")) right.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("other-menu")) scale.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("settings-menu")) down.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("creator-info-menu")) up.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("play-menu")) scale.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("difficulty-sprite")) left.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("normal-mode-bar")) down.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("practice-mode-bar")) down.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("normal-mode-percentage")) down.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("practice-mode-percentage")) down.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("normal-mode-label")) down.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("practice-mode-label")) down.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("high-object-indicator")) up.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("title-label")) up.push_back(node);
        if (auto node = levelInfoLayer->getChildByID("garage-menu")) up.push_back(node);

        fixMenuAnchorPoint(levelInfoLayer->getChildByID("play-menu"));
    }

    auto editLevelLayer = scene->getChildByType<EditLevelLayer>(0);
    if (editLevelLayer) {
        if (auto node = editLevelLayer->getChildByID("level-name-background")) up.push_back(node);
        if (auto node = editLevelLayer->getChildByID("description-background")) up.push_back(node);
        if (auto node = editLevelLayer->getChildByID("level-edit-menu")) scale.push_back(node);
        if (auto node = editLevelLayer->getChildByID("level-length")) down.push_back(node);
        if (auto node = editLevelLayer->getChildByID("level-song")) down.push_back(node);
        if (auto node = editLevelLayer->getChildByID("level-verified")) down.push_back(node);
        if (auto node = editLevelLayer->getChildByID("version-label")) down.push_back(node);
        if (auto node = editLevelLayer->getChildByID("level-id-label")) down.push_back(node);
        if (auto node = editLevelLayer->getChildByID("description-menu")) left.push_back(node);
        if (auto node = editLevelLayer->getChildByID("folder-menu")) left.push_back(node);
        if (auto node = editLevelLayer->getChildByID("bottom-left-art")) left.push_back(node);
        if (auto node = editLevelLayer->getChildByID("bottom-right-art")) right.push_back(node);
        if (auto node = editLevelLayer->getChildByID("back-menu")) left.push_back(node);
        if (auto node = editLevelLayer->getChildByID("level-actions-menu")) right.push_back(node);
        if (auto node = editLevelLayer->getChildByID("info-button-menu")) scale.push_back(node);
        if (auto node = editLevelLayer->getChildByID("level-name-input")) up.push_back(node);
        if (auto node = editLevelLayer->getChildByID("description-input")) up.push_back(node);

        fixMenuAnchorPoint(editLevelLayer->getChildByID("info-button-menu"));
    }

    auto levelSelectLayer = scene->getChildByType<LevelSelectLayer>(0);
    if (levelSelectLayer) {
        if (auto node = levelSelectLayer->getChildByID("ground-layer")) down.push_back(node);
        if (auto node = levelSelectLayer->getChildByID("levels-list")) scale.push_back(node);
        if (auto node = levelSelectLayer->getChildByID("bottom-center-menu")) down.push_back(node);
        if (auto node = levelSelectLayer->getChildByID("info-menu")) right.push_back(node);
        if (auto node = levelSelectLayer->getChildByID("top-bar-sprite")) up.push_back(node);
        if (auto node = levelSelectLayer->getChildByID("bottom-left-corner")) left.push_back(node);
        if (auto node = levelSelectLayer->getChildByID("bottom-right-corner")) right.push_back(node);
        if (auto node = levelSelectLayer->getChildByID("back-menu")) left.push_back(node);
        if (auto node = levelSelectLayer->getChildByID("arrows-menu")) scale.push_back(node);

        fixMenuAnchorPoint(levelSelectLayer->getChildByID("arrows-menu"));
    }

    auto levelAreaInnerLayer = scene->getChildByType<LevelAreaInnerLayer>(0);
    if (levelAreaInnerLayer) {
        // this used to list out every node in main-node but i couldnt be bothered
        if (auto node = levelAreaInnerLayer->getChildByID("main-node")) scale.push_back(node);
        if (auto node = levelAreaInnerLayer->getChildByID("back-menu")) scale.push_back(node);

        fixMenuAnchorPoint(levelAreaInnerLayer->getChildByID("back-menu"));
    }

    auto secretLayer2 = scene->getChildByType<SecretLayer2>(0);
    if (secretLayer2) {
        if (auto node = secretLayer2->getChildByID("textbox-background")) down.push_back(node);
        if (auto node = secretLayer2->getChildByID("vault-name")) up.push_back(node);
        if (auto node = secretLayer2->getChildByID("message")) up.push_back(node);
        if (auto node = secretLayer2->getChildByID("the-challenge-text1")) right.push_back(node);
        if (auto node = secretLayer2->getChildByID("the-challenge-text2")) right.push_back(node);
        if (auto node = secretLayer2->getChildByID("diamonds-icon")) right.push_back(node);
        if (auto node = secretLayer2->getChildByID("diamonds-label")) right.push_back(node);
        if (auto node = secretLayer2->getChildByID("menu")) scale.push_back(node);
        if (auto node = secretLayer2->getChildByID("text-box")) down.push_back(node);

        fixMenuAnchorPoint(secretLayer2->getChildByID("menu"));
    }

    auto gdgLevelLayer = scene->getChildByType<LevelLayer>(0);
    if (gdgLevelLayer) {
        if (auto node = gdgLevelLayer->getChildByID("side-art-bottom-left")) left.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("side-art-bottom-right")) right.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("side-art-top-right")) right.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("CustomSongWidget")) down.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("difficulty-sprite")) left.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("stars-label")) left.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("stars-icon")) left.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("name-label")) up.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("author-label")) up.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("button-menu")) scale.push_back(node);
        if (auto node = gdgLevelLayer->getChildByID("back-menu")) left.push_back(node);

        fixMenuAnchorPoint(gdgLevelLayer->getChildByID("button-menu"));
    }

    auto carouselLayer = scene->getChildByType<ListCarouselLayer>(0);
    if (carouselLayer) {
        if (auto node = carouselLayer->getChildByID("ground-layer")) down.push_back(node);
        if (auto node = carouselLayer->getChildByID("title-label")) up.push_back(node);
        if (auto node = carouselLayer->getChildByID("creator-label")) up.push_back(node);
        if (auto node = carouselLayer->getChildByID("back-button")) left.push_back(node);
        if (auto node = carouselLayer->getChildByID("level-info-button")) right.push_back(node);
        if (auto node = carouselLayer->getChildByID("reload-button")) right.push_back(node);
        if (auto node = carouselLayer->getChildByID("favorite-button")) right.push_back(node);
        if (auto node = carouselLayer->getChildByID("claim-button")) left.push_back(node);
        if (auto node = carouselLayer->getChildByID("death-tracker-button")) right.push_back(node);
        if (auto node = carouselLayer->getChildByID("left-button")) left.push_back(node);
        if (auto node = carouselLayer->getChildByID("right-button")) right.push_back(node);
        if (auto node = carouselLayer->getChildByID("music-label")) down.push_back(node);
        if (auto node = carouselLayer->getChildByID("downloads-container")) left.push_back(node);
        if (auto node = carouselLayer->getChildByID("completions-container")) left.push_back(node);
        if (auto node = carouselLayer->getChildByID("likes-container")) left.push_back(node);
        if (auto node = carouselLayer->getChildByID("scroll-layer")) scale.push_back(node);
    }

    if (auto modSettingsPopup = scene->getChildByType<ModSettingsPopup>(0)) scale.push_back(modSettingsPopup);

    auto move = [duration, entering](std::vector<cocos2d::CCNode*> const& nodes, cocos2d::CCPoint offset) {
        for (auto node : nodes) {
            if (entering) {
                node->setPosition(node->getPosition() + offset);
                node->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCMoveBy::create(duration, -offset)));
            }
            else node->runAction(cocos2d::CCEaseExponentialIn::create(cocos2d::CCMoveBy::create(duration, offset)));
        }
    };

    move(up, { 0.f, 150.f });
    move(down, { 0.f, -150.f });
    move(left, { -150.f, 0.f });
    move(right, { 150.f, 0.f });

    for (auto node : scale) {
        if (entering) {
            auto scaleX = node->getScaleX();
            auto scaleY = node->getScaleY();
            node->setScaleX(scaleX * 1.5f);
            node->setScaleY(scaleY * 1.5f);
            node->runAction(cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(duration, scaleX, scaleY)));
        }
        else node->runAction(cocos2d::CCEaseExponentialIn::create(cocos2d::CCScaleBy::create(duration, 1.5f, 1.5f)));
    }
}

bool CCTransitionPlayLayer::walkInPlayer(PlayerObject* player, IconType gamemode) {
    if (!player->getParent()) return false;

    auto playerPos = player->getParent()->convertToWorldSpace(player->getPosition());
    auto winSize = cocos2d::CCDirector::get()->getWinSize();
    if (playerPos.x <= -15.f) return false;
    if (playerPos.x >= winSize.width + 15.f) return false;
    if (playerPos.y >= winSize.height + 15.f) return false;
    if (playerPos.y <= -15.f) return false;

    auto endX = player->getPositionX();
    float startX;
    if (playerPos.x < winSize.width / 2.f) {
        // player is more to the left
        startX = std::min(playerPos.x - 134.f, -16.f); // either offset 134 units back or fixed 16 units back, whichever is further left
    } else {
        // player is more to the right
        startX = std::max(playerPos.x + 134.f, winSize.width + 16.f);
    }
    startX = player->getParent()->convertToNodeSpace({ startX, 0.f }).x;

    auto distance = endX - startX;

    player->setPositionX(startX);

    cocos2d::CCActionInterval* moveRightAction = cocos2d::CCMoveBy::create(m_fDuration, { distance, 0.f });

    switch (gamemode) {
        // run in
        case IconType::Robot: {
            player->m_robotSprite->runAnimationForced("run");
        } break;

        // walk in
        case IconType::Spider: {
            player->m_spiderSprite->runAnimationForced("walk");
        } break;

        // rotate in
        case IconType::Ball: {
            // s=r*theta or something so angle in radians=distance/radius
            runEnterAction(player, cocos2d::CCEaseBackOut::create(cocos2d::CCRotateBy::create(m_fDuration, distance / (30.f * player->m_vehicleSize) * kmPIUnder180)));
            moveRightAction = cocos2d::CCEaseBackOut::create(moveRightAction);
        } break;

        // pick a random enter animation
        case IconType::Ship:
        case IconType::Ufo:
        case IconType::Swing:
        case IconType::Wave:
        case IconType::Cube: {
            this->createWalkInAnimation(player, distance, &moveRightAction);
        } break;

        // wtf
        case IconType::Item:
        case IconType::Special:
        case IconType::DeathEffect:
        case IconType::ShipFire:
        case IconType::Jetpack: // (jetpack uses IconType::Ship)
            break;
    }

    runEnterAction(player, moveRightAction);

    return true;
}

// this doesn't and probably won't ever support the player being rotated
// it's not like this runs very often anyway how often does the player start onscreen
void CCTransitionPlayLayer::createWalkInAnimation(PlayerObject* player, float distance, cocos2d::CCActionInterval** moveRightAction) {
    auto forceAnchorPoint = [player](cocos2d::CCPoint pos) {
        auto size = 30.f * player->m_vehicleSize;
        player->setContentSize({ size, size });
        player->setAnchorPoint(pos - cocos2d::CCPoint{ .5f, .5f });
        player->ignoreAnchorPointForPosition(true);
    };

    auto resetAnchorPoint = [player]() {
        player->setContentSize({ 0.f, 0.f });
        player->setAnchorPoint({ .5f, .5f });
        player->ignoreAnchorPointForPosition(false);
    };

    auto moveRightDurationLength = m_fDuration * .5f;

    switch (geode::utils::random::generate(0, 4)) {
        case 0: {
            // jump
            auto jumpDuration = m_fDuration * .5f;
            auto squishDuration = m_fDuration * .25f;

            player->setRotation(-180.f);
            runEnterAction(player, cocos2d::CCSequence::create(
                cocos2d::CCSpawn::createWithTwoActions(
                    cocos2d::CCRotateBy::create(jumpDuration, 180.f),
                    cocos2d::CCSequence::createWithTwoActions(
                        cocos2d::CCEaseSineOut::create(cocos2d::CCMoveBy::create(jumpDuration / 2.f, { 0.f, 64.f * player->m_vehicleSize })),
                        cocos2d::CCEaseSineIn::create(cocos2d::CCMoveBy::create(jumpDuration / 2.f, { 0.f, -64.f * player->m_vehicleSize }))
                    )
                ),
                geode::cocos::CallFuncExt::create([forceAnchorPoint] {
                    // set the anchor point to the bottom middle so we can scale around that point
                    forceAnchorPoint({ .5f, 0.f });
                }),
                cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(squishDuration / 2.f, 1.4f, .7f)),
                cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(squishDuration / 2.f, 1.f, 1.f)),
                geode::cocos::CallFuncExt::create(resetAnchorPoint),
                nullptr
            ));
        } break;

        case 1: {
            // rotate in
            auto rotateDuration = m_fDuration * .5f;
            auto resetDuration = m_fDuration * .5f;

            runEnterAction(player, cocos2d::CCSequence::createWithTwoActions(
                cocos2d::CCRotateBy::create(rotateDuration, distance / (30.f * player->m_vehicleSize) * kmPIUnder180),
                cocos2d::CCSpawn::createWithTwoActions(
                    cocos2d::CCRotateTo::create(resetDuration, 0.f),
                    cocos2d::CCSequence::createWithTwoActions(
                        cocos2d::CCEaseExponentialOut::create(cocos2d::CCMoveBy::create(resetDuration / 2.f, { 0.f, 30.f })),
                        cocos2d::CCEaseExponentialIn::create(cocos2d::CCMoveBy::create(resetDuration / 2.f, { 0.f, -30.f }))
                    )
                )
            ));
        } break;

        case 2: {
            // throw in
            auto throwDuration = m_fDuration * .8f;
            auto squishDuration = m_fDuration * .2f;

            auto origY = player->getPositionY();
            auto newY = player->getParent()->convertToNodeSpace({ 0.f, -80.f }).y;
            player->setPositionY(newY);
            player->setRotation(-180.f);

            runEnterAction(player, cocos2d::CCSequence::create(
                cocos2d::CCSpawn::createWithTwoActions(
                    cocos2d::CCRotateBy::create(throwDuration, -540.f),
                    cocos2d::CCSequence::createWithTwoActions(
                        cocos2d::CCEaseSineOut::create(cocos2d::CCMoveBy::create(throwDuration * .625f, { 0.f, (origY - newY) + 60.f })),
                        cocos2d::CCEaseSineIn::create(cocos2d::CCMoveBy::create(throwDuration * .375f, { 0.f, -60.f }))
                    )
                ),

                // see above
                geode::cocos::CallFuncExt::create([forceAnchorPoint] { forceAnchorPoint({ .5f, 0.f }); }),
                cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(squishDuration / 2.f, 1.2f, .9f)),
                cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(squishDuration / 2.f, 1.f, 1.f)),
                geode::cocos::CallFuncExt::create(resetAnchorPoint),
                nullptr
            ));

            moveRightDurationLength = throwDuration;
            *moveRightAction = cocos2d::CCEaseSineInOut::create(*moveRightAction);
        } break;

        case 3: {
            // boring slide in
            moveRightDurationLength = m_fDuration;
            *moveRightAction = cocos2d::CCEaseExponentialOut::create(*moveRightAction);
        } break;
    }

    (*moveRightAction)->m_fDuration = moveRightDurationLength;
}

bool CCTransitionPlayLayerExit::supports(cocos2d::CCScene* scene) {
    return scene->getChildByType<LevelInfoLayer>(0)
        || scene->getChildByType<EditLevelLayer>(0)
        || scene->getChildByType<LevelSelectLayer>(0)
        || scene->getChildByType<LevelAreaInnerLayer>(0)
        || scene->getChildByType<SecretLayer2>(0)
        || scene->getChildByType<LevelLayer>(0)
        || scene->getChildByType<ListCarouselLayer>(0);
}

// the game may be paused, which leaves the actions of a node paused too
static void runExitAction(cocos2d::CCNode* node, cocos2d::CCAction* action) {
    node->runAction(action);
    node->resumeSchedulerAndActions();
}

// trails and particles can't be animated with the rest, and would stay over the page until the end
static void hideEffects(cocos2d::CCNode* node) {
    if (
        geode::cast::typeinfo_cast<cocos2d::CCParticleSystem*>(node)
        || geode::cast::typeinfo_cast<cocos2d::CCMotionStreak*>(node)
        || geode::cast::typeinfo_cast<cocos2d::CCDrawNode*>(node)
    ) {
        node->setVisible(false);
        return;
    }

    for (auto child : node->getChildrenExt()) hideEffects(child);
}

static void walkOutPlayer(PlayerObject* player, float duration) {
    if (!player->isVisible() || !player->getParent()) return;

    auto winSize = cocos2d::CCDirector::get()->getWinSize();
    auto pos = player->getParent()->convertToWorldSpace(player->getPosition());
    if (pos.x <= -15.f || pos.x >= winSize.width + 15.f || pos.y <= -15.f || pos.y >= winSize.height + 15.f) return;

    // leave from the side walkInPlayer would have entered from
    auto endX = pos.x < winSize.width / 2.f ? std::min(pos.x - 134.f, -30.f) : std::max(pos.x + 134.f, winSize.width + 30.f);
    auto distance = player->getParent()->convertToNodeSpace({ endX, 0.f }).x - player->getPositionX();

    cocos2d::CCActionInterval* move = cocos2d::CCMoveBy::create(duration, { distance, 0.f });
    runExitAction(player, cocos2d::CCEaseSineIn::create(move));

    if (player->m_isRobot) player->m_robotSprite->runAnimationForced("run");
    else if (player->m_isSpider) player->m_spiderSprite->runAnimationForced("walk");
    else runExitAction(player, cocos2d::CCEaseSineIn::create(cocos2d::CCRotateBy::create(duration, distance / (30.f * player->m_vehicleSize) * kmPIUnder180)));

    // turn around to walk back
    if ((player->m_isRobot || player->m_isSpider) && distance < 0.f) {
        player->m_mainLayer->setScaleX(-player->m_mainLayer->getScaleX());
    }
}

void CCTransitionPlayLayerExit::onEnter() {
    CCScene::onEnter();

    if (geode::Mod::get()->getSettingValue<bool>("override-length")) {
        m_fDuration = 1.f;
    }
    auto duration = m_fDuration;

#ifdef NDEBUG
    cocos2d::CCTouchDispatcher::get()->setDispatchEvents(false);
#else
    cocos2d::CCTouchDispatcher::get()->setDispatchEvents(true);
#endif

    auto fakeChildren = cocos2d::CCArray::createWithCapacity(2);
    fakeChildren->addObject(m_pOutScene);
    fakeChildren->addObject(m_pInScene);
    this->setUserObject("geode.devtools/extra-children", fakeChildren);

    m_pOutScene->onExitTransitionDidStart();
    m_pInScene->resumeSchedulerAndActions(); // call instead of onEnter
    setFakeIsRunningRecursive(m_pInScene, true);

    // onQuit already unscheduled it, so nothing in the level moves on its own anymore
    auto playLayer = m_pOutScene->getChildByType<PlayLayer>(0);
    auto winSize = cocos2d::CCDirector::get()->getWinSize();

    auto easeIn = [duration](cocos2d::CCActionInterval* action) {
        return cocos2d::CCEaseExponentialIn::create(action);
    };
    auto fadeOut = [](float time) { return cocos2d::CCFadeTo::create(time, 0); };

    if (auto rewindBackground = playLayer->getChildByID("undefined0.rewind/bg-gradient")) rewindBackground->setVisible(false);
    hideEffects(playLayer);

    // Level Info Backgrounds draws the same background and ground on the page, show those right away
    if (getPageWithBackground(m_pInScene)) {
        playLayer->m_background->setVisible(false);
        playLayer->m_groundLayer->setVisible(false);
    }

    playLayer->m_background->setBlendFunc({ GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA });
    runExitAction(playLayer->m_background, fadeOut(duration * .5f));

    runExitAction(playLayer->m_groundLayer, easeIn(cocos2d::CCMoveBy::create(duration, { 0.f, -120.f })));
    runExitAction(playLayer->m_groundLayer2, easeIn(cocos2d::CCMoveBy::create(duration, { 0.f, 120.f })));

    if (playLayer->m_middleground) {
        for (auto batch : { playLayer->m_middleground->m_mg1BatchNode, playLayer->m_middleground->m_mg2BatchNode }) {
            for (auto sprite : batch->getChildrenExt()) {
                runExitAction(sprite, fadeOut(duration));
                runExitAction(sprite, easeIn(cocos2d::CCMoveBy::create(duration, { 500.f, 0.f })));
            }
        }
    }

    runExitAction(playLayer->m_attemptLabel, fadeOut(duration * .5f));
    runExitAction(playLayer->m_uiLayer, easeIn(cocos2d::CCScaleTo::create(duration, 0.f)));

    if (auto megahackUI = playLayer->getChildByType<status::Manager>(0)) {
        megahackUI->setAnchorPoint({ .5f, .5f });
        megahackUI->setPosition(winSize / 2.f);
        runExitAction(megahackUI, easeIn(cocos2d::CCScaleTo::create(duration, 0.f)));
    }

    playLayer->m_uiTriggerUI->setAnchorPoint({ .5f, .5f });
    playLayer->m_uiTriggerUI->setPosition(winSize / 2.f);
    playLayer->m_uiTriggerUI->setContentSize(winSize);
    runExitAction(playLayer->m_uiTriggerUI, easeIn(cocos2d::CCScaleTo::create(duration, 0.f)));

    for (auto node : { static_cast<cocos2d::CCNode*>(playLayer->m_progressBar), static_cast<cocos2d::CCNode*>(playLayer->m_percentageLabel), static_cast<cocos2d::CCNode*>(playLayer->m_infoLabel) }) {
        if (node) runExitAction(node, cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(duration * .5f, 0.f)));
    }

    // the menus over the level, the quit button was pressed in one of these
    for (auto parent : { static_cast<cocos2d::CCNode*>(m_pOutScene), static_cast<cocos2d::CCNode*>(playLayer) }) {
        for (cocos2d::CCLayerColor* menu : {
            static_cast<cocos2d::CCLayerColor*>(parent->getChildByType<PauseLayer>(0)),
            static_cast<cocos2d::CCLayerColor*>(parent->getChildByType<EndLevelLayer>(0))
        }) {
            if (!menu) continue;
            runExitAction(menu, fadeOut(duration * .25f));
            runExitAction(menu, cocos2d::CCEaseExponentialOut::create(cocos2d::CCScaleTo::create(duration * .5f, 0.f)));
        }
    }

    auto shaderSprite = playLayer->m_shaderLayer->m_sprite;
    auto origShaderLayerBlendFunc = shaderSprite->getBlendFunc();
    shaderSprite->stopAllActions();
    shaderSprite->setOpacity(255);
    shaderSprite->setBlendFunc({ GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA }); // see CCTransitionPlayLayerExit::draw
    runExitAction(shaderSprite, cocos2d::CCFadeOut::create(duration));

    bool isPlayer2Running = playLayer->m_player2->isRunning();
    setFakeIsRunningRecursive(playLayer->m_player2, true);
    walkOutPlayer(playLayer->m_player1, duration);
    walkOutPlayer(playLayer->m_player2, duration);

    // objects, the right side of the screen leaves first
    bool useLegacyEase = geode::Mod::get()->getSettingValue<bool>("legacy-easing");

    for (int i = 0; i < playLayer->m_activeObjectsCount; i++) {
        auto obj = playLayer->m_activeObjects[i];
        if (!obj || !obj->getParent()) continue;

        auto percentage = std::clamp(obj->getParent()->convertToWorldSpace(obj->getPosition()).x / winSize.width, 0.f, 1.f);

        auto createBlockXEase = [useLegacyEase](cocos2d::CCActionInterval* action) -> cocos2d::CCActionInterval* {
            if (useLegacyEase) return cocos2d::CCEaseBounceIn::create(action);
            else return cocos2d::CCEaseSineIn::create(action);
        };

        runExitAction(obj, cocos2d::CCSequence::createWithTwoActions(
            cocos2d::CCDelayTime::create((1.f - percentage) * .5f * duration),
            cocos2d::CCSpawn::create(
                createBlockXEase(cocos2d::CCMoveBy::create(.5f * duration, { 50.f, 0.f })),
                easeIn(cocos2d::CCMoveBy::create(.5f * duration, { 0.f, -100.f })),
                cocos2d::CCEaseSineIn::create(cocos2d::CCScaleTo::create(.5f * duration, 0.f, 0.f)),
                cocos2d::CCEaseSineIn::create(cocos2d::CCRotateBy::create(.5f * duration, 50.f, 50.f)),
                fadeOut(.5f * duration),
                nullptr
            )
        ));
    }

    for (auto [i, gradient] : geode::cocos::CCDictionaryExt<int, GJGradientLayer>(playLayer->m_gradientLayers)) {
        runExitAction(gradient, fadeOut(duration));
    }

    if (geode::Mod::get()->getSettingValue<bool>("animate-out-level-page")) {
        animatePage(m_pInScene, duration, true);
    }

    this->runAction(cocos2d::CCSequence::createWithTwoActions(
        cocos2d::CCDelayTime::create(duration),

        // cleanup
        geode::cocos::CallFuncExt::create([=, this] {
            setFakeIsRunningRecursive(m_pInScene, false);
            if (!isPlayer2Running) setFakeIsRunningRecursive(playLayer->m_player2, false);

            playLayer->m_uiTriggerUI->setPosition({ 0.f, 0.f });
            playLayer->m_uiTriggerUI->setContentSize({ 0.f, 0.f });

            shaderSprite->stopAllActions();
            shaderSprite->setBlendFunc(origShaderLayerBlendFunc);
            shaderSprite->setOpacity(255);

            CCTransitionScene::finish(); // also hides the out scene
        })
    ));

    playLayer->updateShaderLayer(0.f);
    this->scheduleUpdate();
}

void CCTransitionPlayLayerExit::update(float dt) {
    m_pOutScene->getChildByType<PlayLayer>(0)->updateShaderLayer(0.f);
}

void CCTransitionPlayLayerExit::draw() {
    auto playLayer = m_pOutScene->getChildByType<PlayLayer>(0);

    // the level leaves on top of the page
    m_pInScene->visit();

    glBlendColor(.0f, .0f, .0f, playLayer->m_shaderLayer->m_sprite->getOpacity() / 255.f);
    m_pOutScene->visit();
    glBlendColor(0.f, 0.f, 0.f, 0.f);
}
