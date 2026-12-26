#include "CCDirector.hpp"
#include "CCTransitionPlayLayer.hpp"

void HookedCCDirector::onModify(auto& self) {
    (void)self.setHookPriorityPost("cocos2d::CCDirector::replaceScene", geode::Priority::Last);
}

// the transition is already constructed, so its class is changed by swapping the vtable
template <class Transition>
static void useVTable(cocos2d::CCScene* scene) {
    static void* vtable = []() -> void* {
        Transition temp;
        // dtor releases both of these
        temp.m_pInScene = cocos2d::CCScene::create();
        temp.m_pOutScene = cocos2d::CCScene::create();
        return *(void**)&temp;
    }();

    *(void**)scene = vtable;
}

bool HookedCCDirector::replaceScene(cocos2d::CCScene* scene) {
    auto cast = geode::cast::typeinfo_cast<cocos2d::CCTransitionFade*>(scene);
    if (!cast) {
        return CCDirector::replaceScene(scene);
    }

    if (cast->m_pInScene->getChildByType<PlayLayer>(0)) {
        useVTable<CCTransitionPlayLayer>(scene);
    }
    else if (
        geode::Mod::get()->getSettingValue<bool>("smooth-level-exit")
        && cast->m_pOutScene->getChildByType<PlayLayer>(0)
        && CCTransitionPlayLayerExit::supports(cast->m_pInScene)
    ) {
        useVTable<CCTransitionPlayLayerExit>(scene);
    }

    return CCDirector::replaceScene(scene);
}
