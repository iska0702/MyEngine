// Explicit, bounded editor integration checks; never write the user's scene.
#if defined(ENGINE_EDITOR)
bool Application::RunEditorWorkflowChecks(){
    const std::string original=CaptureScene();
    auto check=[](bool value,const char* message){if(!value)throw std::runtime_error(message);};
    try{
        {
            EngineRender::HlodVisibility hlod;
            auto originalScene = CaptureScene();
            m_renderer->SpawnCube({0,2,0});
            auto& models = m_renderer->GetModels();
            const size_t detail = models.size() - 1;
            models[detail].hlod = {"workflow cluster", false, 20.f};
            m_renderer->SpawnCube({0,2,0});
            const size_t proxy = models.size() - 1;
            models[proxy].hlod = {"workflow cluster", true, 20.f};
            ApplyScene(CaptureScene());
            auto update = [&](float x) { hlod.Update(XMFLOAT3{x,2,0}, models, m_renderer->GetDynamicModels()); };
            auto visible = [&](size_t index) { return hlod.Visible(models[index].visible, models[index].hlod); };
            update(3);
            check(visible(detail) && !visible(proxy), "HLOD details did not render near the camera");
            update(22);
            check(!visible(detail) && visible(proxy) && !models[proxy].hasCollision &&
                models[detail].hasCollision, "HLOD proxy did not replace the render group without replacing collision");
            update(19);
            check(visible(proxy), "HLOD hysteresis did not hold the proxy");
            update(17);
            check(visible(detail) && !visible(proxy), "HLOD detail did not return on approach");
            models[proxy].visible = false;
            update(30);
            check(visible(detail) && !visible(proxy), "Invalid HLOD proxy hid the detail geometry");
            ApplyScene(originalScene);
            std::cout << "[HLOD] PASS: near/far visibility, hysteresis, scene storage and collision preservation\n";
        }
#if defined(_WIN32)
        {
            EngineUI::GraphicsAutoTune tune;
            const auto originalTechnique = m_renderer->GetUpscaleTechnique();
            const bool originalVSync = m_renderer->IsVSyncEnabled();
            check(tune.Start(*m_renderer, UpscaleTechnique::None, 60) && !m_renderer->IsVSyncEnabled(),
                "Graphics auto-tune did not suspend V-Sync");
            tune.Cancel(*m_renderer);
            check(!tune.Running() && m_renderer->GetUpscaleTechnique() == originalTechnique &&
                m_renderer->IsVSyncEnabled() == originalVSync, "Graphics auto-tune did not roll back");
            check(tune.Start(*m_renderer, UpscaleTechnique::None, 60), "Could not restart graphics auto-tune");
            bool applied = false;
            for (int i = 0; i < 150 && !applied; ++i) applied = tune.Update(*m_renderer, .01f);
            check(applied && tune.ResultFps() > 99.f && m_renderer->GetUpscaleTechnique() == UpscaleTechnique::None &&
                m_renderer->IsVSyncEnabled() == originalVSync, "Graphics auto-tune did not apply a matching profile");
            ApplyScene(original);
            std::cout << "[Graphics auto-tune] PASS: timing restoration, cancellation and profile selection\n";
        }
#endif
        const size_t originalCount=m_renderer->GetModels().size();
        EngineEditor::History history;history.Reset(original);
        m_renderer->SpawnCube({80,4,80});auto& cube=m_renderer->GetModels().back();cube.name="Workflow authored cube";cube.geometryName="Cube";
        cube.physicsMass=6;cube.collider.offset={.2f,.3f,.4f};cube.gameplay.trigger=true;cube.gameplay.target="Workflow door";cube.material.roughness=.27f;
        const std::string edited=CaptureScene();history.Commit(edited);
        ApplyScene(*history.Undo());check(m_renderer->GetModels().size()==originalCount,"Undo create failed");
        ApplyScene(*history.Redo());check(m_renderer->GetModels().back().name=="Workflow authored cube"&&m_renderer->GetModels().back().physicsMass==6&&m_renderer->GetModels().back().gameplay.target=="Workflow door","Redo lost model properties");
        m_renderer->GetModels().pop_back();history.Commit(CaptureScene());ApplyScene(*history.Undo());check(m_renderer->GetModels().size()==originalCount+1,"Undo delete failed");
        auto material=EngineAsset::EncodeMaterial(m_renderer->GetModels().back().material);Renderer::PBRMaterial decoded;
        auto tessMaterial=m_renderer->GetModels().back().material;
        tessMaterial.tessellation={true,7,.8f,3,70};
        check(EngineAsset::DecodeMaterial(EngineAsset::EncodeMaterial(tessMaterial),decoded,nullptr)&&decoded.tessellation.enabled&&decoded.tessellation.factor==7&&decoded.tessellation.farDistance==70,"Tessellation material roundtrip failed");
        auto legacy=material;legacy.replace(0,7,"IDKMAT1");legacy=legacy.substr(0,legacy.find_last_of('"')+1);
        check(EngineAsset::DecodeMaterial(legacy,decoded,nullptr)&&!decoded.tessellation.enabled,"Legacy material compatibility failed");
        m_renderer->GetModels().back().material.tessellation=tessMaterial.tessellation;
        auto tessSnapshot=CaptureScene();ApplyScene(tessSnapshot);
        check(m_renderer->GetModels().back().material.tessellation.factor==7&&m_renderer->GetModels().back().material.tessellation.enabled,"Tessellation scene roundtrip failed");
        check(EngineAsset::DecodeMaterial(material,decoded,m_renderer.get())&&std::abs(decoded.roughness-.27f)<.0001f,"Material roundtrip failed");
        auto prefab=std::make_shared<EnginePrefab::Prefab>("WorkflowRegression");auto& data=prefab->GetRootData();data.name="Workflow root";data.hasMesh=true;data.meshType="Cube";data.localScale={2,1,1};
        data.properties["model_settings"]=EngineAsset::EncodeModelAsset(m_renderer->GetModels().back());
        auto path=EngineDiagnostics::Directory()/"WorkflowRegression.prefab";
        auto& system=EnginePrefab::PrefabSystem::Get();check(system.SavePrefab(prefab,path.generic_string()),"Prefab save failed");prefab=system.LoadPrefab(path.generic_string());check(bool(prefab),"Prefab reload failed");
        auto node=system.InstantiateWithRenderer(prefab->GetName(),m_renderer.get(),nullptr,{85,2,85});check(bool(node),"Prefab instantiation failed");
        auto& instance=m_renderer->GetModels().back();check(instance.prefabSource==prefab->GetName()&&instance.physicsMass==6&&std::abs(instance.collider.offset.x-.2f)<.0001f&&std::abs(instance.position.x-85)<.01f&&std::abs(instance.scale.x-2)<.01f,"Prefab settings or transforms lost");
        auto snapshot=CaptureScene();ApplyScene(snapshot);check(EngineScene::SceneGraph::Get().FindNode("Workflow root")!=nullptr,"Hierarchy lost after restore");
        auto& saves=EngineSave::SaveManager::Get();auto slot=(EngineDiagnostics::Directory()/"workflow-roundtrip.save").generic_string();
        check(saves.SaveGame(snapshot,"",slot),"Recovery save failed");EngineSave::SavePackage package;
        check(saves.LoadGame(package,slot)&&package.sceneData==snapshot,"Recovery roundtrip failed");
        ApplyScene(original);
        m_renderer->SpawnCube({70,5,70});auto& body=m_renderer->GetModels().back();body.name="Workflow falling cube";body.geometryName="Cube";body.physicsBodyType=2;body.physicsMass=2;
        auto& physics=EnginePhysics::PhysicsSystem::Get();physics.ApplyModelPhysics(m_renderer.get(),body.modelId,false);physics.SetPaused(false);
        for(int i=0;i<20;++i)physics.Update(1.f/60,m_renderer.get(),m_window.get(),m_camera.get());
        float fallen=m_renderer->GetModels().back().position.y;check(fallen<4.95f,"Rigid body did not fall");
        physics.SetPaused(true);physics.Update(1.f/60,m_renderer.get(),m_window.get(),m_camera.get());check(std::abs(m_renderer->GetModels().back().position.y-fallen)<.001f,"Pause reset physics pose");
        physics.SingleStep();physics.Update(1.f/60,m_renderer.get(),m_window.get(),m_camera.get());check(m_renderer->GetModels().back().position.y<fallen,"Single step did not advance physics");
        ApplyScene(original);physics.SetPaused(true);
        {
            const auto meshPath = EngineDiagnostics::Directory() / "workflow-reimport.obj";
            auto writeMesh = [&](bool expanded) {
                std::ofstream file(meshPath, std::ios::trunc);
                file << "v 0 0 0\nv 1 0 0\nv 0 1 0\n";
                if (expanded) file << "v 0 0 1\n";
                file << "f 1 2 3\n";
                if (expanded) file << "f 1 4 2\n";
                file.close();
                check(bool(file), "Cannot write reimport fixture");
            };
            writeMesh(false);
            const auto source = meshPath.string();
            auto& models = m_renderer->GetDynamicModels();
            const auto before = models.size();
            m_renderer->SpawnDynamicRenderModel(source.c_str(), {90, 2, 90});
            check(models.size() == before + 1, "Initial OBJ import failed");
            auto& mesh = models.back();
            const auto id = mesh.modelId;
            mesh.scale = {2, 3, 4};
            mesh.collider.offset.x = .25f;
            mesh.material.roughness = .4f;
            writeMesh(true);
            check(m_renderer->ReimportDynamicModel(id), "OBJ reimport failed");
            check(models.size() == before + 1 && mesh.modelId == id && mesh.indexCount == 6 &&
                mesh.collisionMesh.indices.size() == 6 && mesh.position.x == 90 &&
                mesh.scale.y == 3 && mesh.collider.offset.x == .25f && mesh.material.roughness == .4f,
                "Reimport changed object settings or left stale geometry");
            std::ofstream(meshPath, std::ios::trunc) << "invalid mesh\n";
            check(!m_renderer->ReimportDynamicModel(id) && mesh.indexCount == 6,
                "Failed reimport replaced valid geometry");
            ApplyScene(original);
            std::cout << "[Reimport] PASS: render and collision mesh refreshed, object settings and failed imports preserved\n";
        }
        m_renderer->SpawnCube({90,2,90});m_renderer->GetModels().back().name="Workflow door";m_renderer->GetModels().back().gameplay.door=true;
        m_renderer->SpawnCube({90,2,90});auto& trigger=m_renderer->GetModels().back();trigger.gameplay.trigger=true;trigger.gameplay.target="Workflow door";
        for(int i=0;i<10;++i)m_gameplay->Update(*m_renderer,{90,2,90},.05f,false);
        check(m_renderer->GetModels()[originalCount].rotation.y>1,"Trigger did not open target door");
        m_renderer->SpawnCube({90,2,90});m_renderer->GetModels().back().gameplay.pickup=true;
        m_gameplay->Update(*m_renderer,{90,2,90},.05f,true);check(!m_renderer->GetModels().back().visible&&!m_renderer->GetModels().back().hasCollision,"Pickup did not disable rendering and collision");
        ApplyScene(original);
        m_renderer->SpawnCube({90,2,90});
        auto& dialogue = m_renderer->GetModels().back();
        dialogue.gameplay.dialogue = "Accept the delivery?";
        dialogue.gameplay.choices = {{"Accept", "Delivery accepted", "workflow.delivery"}, {"Decline", {}, {}}};
        m_renderer->SpawnCube({100,2,100});
        auto& accepted = m_renderer->GetModels().back();
        accepted.name = "Delivery accepted";
        accepted.gameplay.dialogue = "Take the parcel.";
        accepted.gameplay.requiredQuestFlag = "workflow.delivery";
        ApplyScene(CaptureScene());
        m_gameplay->Update(*m_renderer,{100,2,100},.05f,true);
        check(m_gameplay->GetMessage().empty(), "Quest flag failed to gate dialogue");
        m_gameplay->Update(*m_renderer,{90,2,90},.05f,true);
        check(m_gameplay->GetMessage().find("2. Decline") != std::string::npos, "Dialogue choices did not load");
        m_gameplay->Choose(*m_renderer, 0);
        check(m_gameplay->GetMessage().find("Take the parcel.") != std::string::npos, "Quest choice did not unlock dialogue branch");
        m_gameplay->Choose(*m_renderer, 0);
        check(m_gameplay->GetMessage().empty(), "Dialogue did not close");
        ApplyScene(original);
        auto vehicleId=physics.SpawnVehicle(m_renderer.get(),{75,2,75});
        auto vehicleModel=[&]()->Renderer::RenderModel&{for(auto& m:m_renderer->GetModels())if(m.modelId==vehicleId)return m;throw std::runtime_error("Vehicle missing");};
        check(vehicleId!=0&&m_renderer->GetModels().size()==originalCount+14,"Vehicle assembly creation failed");
        auto assembly=vehicleModel().vehicle.assembly;auto document=CaptureScene();ApplyScene(document);
        for(auto& m:m_renderer->GetModels())if(m.vehicle.assembly==assembly&&m.vehicle.part==0)vehicleId=m.modelId;
        check(vehicleModel().vehicle.enabled&&vehicleModel().physicsMass==1200,"Vehicle scene settings lost");
        auto encodedVehicle=EngineAsset::EncodeModelAsset(vehicleModel());auto copy=vehicleModel();copy.vehicle={};
        check(EngineAsset::DecodeModelAsset(encodedVehicle,copy,m_renderer.get())&&copy.vehicle.assembly==assembly,"Vehicle prefab settings lost");
        auto tick=[&](int frames){for(int i=0;i<frames;++i){physics.SimulateStep(1.f/60,m_renderer.get());physics.SyncAllActorsToScene(m_renderer.get());}physics.UpdateVehicleVisuals(m_renderer.get());};
        physics.SetVehicleInput(vehicleId,0,0,0);tick(240);
        std::cout<<"[Vehicle settle] contacts="<<physics.VehicleContacts(vehicleId)<<" position="<<vehicleModel().position.x<<","<<vehicleModel().position.y<<","<<vehicleModel().position.z<<" speed="<<physics.VehicleSpeed(vehicleId)<<" RPM="<<physics.VehicleRPM(vehicleId)<<"\n";
        check(physics.VehicleContacts(vehicleId)==4&&std::isfinite(vehicleModel().position.y)&&vehicleModel().position.y>.3f,"Vehicle suspension did not settle on four contacts");
        float startZ=vehicleModel().position.z;physics.SetVehicleInput(vehicleId,1,0,0);tick(120);
        float speed=std::abs(physics.VehicleSpeed(vehicleId));check(vehicleModel().position.z>startZ+1&&speed>1,"Vehicle did not accelerate");
        physics.SetVehicleInput(vehicleId,0,0,1);tick(180);check(std::abs(physics.VehicleSpeed(vehicleId))<speed*.5f,"Vehicle brakes did not slow the car");
        float heading=vehicleModel().rotation.y;physics.SetVehicleInput(vehicleId,1,.7f,0);tick(120);
        check(std::abs(vehicleModel().rotation.y-heading)>2,"Vehicle steering did not turn the body");
        physics.SetVehicleInput(vehicleId,0,0,1);tick(180);physics.SetVehicleInput(vehicleId,-1,0,0);tick(180);
        check(physics.VehicleSpeed(vehicleId)<-1,"Vehicle reverse did not engage");
        std::cout<<"[Vehicle] PASS: assembly, scene/prefab settings, four suspension contacts, acceleration, braking, steering and reverse\n";
        ApplyScene(original);physics.SetPaused(true);m_editHistory.Reset(CaptureScene());
        {
            auto& rain=EngineRain::RainSystem::Get();auto saved=rain.GetSettings();
            struct RestoreRain {EngineRain::RainSystem& rain;EngineRain::RainSettings saved;~RestoreRain(){rain.GetSettings()=saved;}} restore{rain,saved};
            auto& settings=rain.GetSettings();settings.enabled=false;rain.Update(1.f/60,{0,1.6f,0},{});
            settings.enabled=true;settings.intensity=1;settings.useCustomParticleCount=true;settings.particleCount=1000;
            settings.areaRadius=4;settings.areaHeight=4;settings.surface.enabled=true;settings.surface.splashesEnabled=true;
            for(int cycle=0;cycle<2;++cycle){
                int peak=0;for(int i=0;i<180;++i){rain.Update(1.f/60,{0,1.6f,0},{});peak=(std::max)(peak,rain.GetDebugStats().activeSplashes);}
                check(peak>0,"Rain impacts vanished after enable toggle");
                settings.enabled=false;rain.Update(1.f/60,{0,1.6f,0},{});
                check(rain.GetDebugStats().activeSplashes==0,"Disabled rain retained visible splashes");settings.enabled=true;
            }
            std::cout<<"[Rain] PASS: ground impacts and splash pool survive repeated disable/enable\n";
            settings.surface.splashesEnabled=false;
            settings.surface.surfaceFlowEnabled=true;
            settings.wind.direction={1,0,0};
            settings.wind.speed=12;
            settings.wind.gustStrength=0;
            const std::vector<Camera::CollisionBox> wall{{{-.02f,-1,-30},{.02f,30,30}}};
            const EngineRain::RainSystem::SurfaceTrace wallTrace = [](const XMFLOAT3& from, const XMFLOAT3& to, XMFLOAT3& hit, XMFLOAT3& normal) {
                if (from.x >= 0 || to.x < 0) return false;
                const float fraction = -from.x / (to.x-from.x);
                hit={0,from.y+(to.y-from.y)*fraction,from.z+(to.z-from.z)*fraction};
                normal={-1,0,0};
                return hit.y>=0;
            };
            int runoffPeak=0;
            for(int i=0;i<180;++i) {
                rain.Update(1.f/60,{0,1.6f,0},wall,wallTrace);
                runoffPeak=(std::max)(runoffPeak,rain.GetDebugStats().activeRunoffs);
            }
            check(runoffPeak>0 && rain.GetDebugStats().activeSplashes==0,"Wall runoff did not follow contact surface");
            settings.surface.surfaceFlowEnabled=false;
            rain.Update(1.f/60,{0,1.6f,0},wall,wallTrace);
            check(rain.GetDebugStats().activeRunoffs==0,"Disabled water trails stayed active");
            std::cout<<"[Rain runoff] PASS: wall contact, independent runoff and disable toggle\n";
            rain.SetWeatherPreset(EngineRain::WeatherPreset::Snow);
            const auto snowScene=CaptureScene();
            rain.SetWeatherPreset(EngineRain::WeatherPreset::Clear);
            ApplyScene(snowScene);
            check(settings.weather==EngineRain::WeatherPreset::Snow && settings.enabled &&
                settings.fallSpeed<3.f && settings.dropWidth>.05f,"Snow preset did not survive scene reload");
            for(int i=0;i<180;++i)rain.Update(1.f/60,{0,1.6f,0},{});
            const auto& snowStats=rain.GetDebugStats();
            check(snowStats.activeParticles>0 && snowStats.activeSplashes==0 && snowStats.currentWetness==0 &&
                snowStats.currentPuddle==0,"Snow did not render as dry precipitation");
            rain.SetWeatherPreset(EngineRain::WeatherPreset::Rain);
            check(settings.fallSpeed>10.f && settings.dropWidth<.05f,"Rain did not restore drop dimensions");
            settings.temperatureC=-4.f;
            settings.automaticPrecipitation=true;
            const auto coldScene=CaptureScene();
            ApplyScene(coldScene);
            check(settings.temperatureC==-4.f && settings.automaticPrecipitation,"Weather temperature did not survive reload");
            rain.Update(1.f/60,{0,1.6f,0},{});
            check(settings.weather==EngineRain::WeatherPreset::Snow,"Cold automatic precipitation did not switch to snow");
            settings.temperatureC=4.f;
            rain.Update(1.f/60,{0,1.6f,0},{});
            check(settings.weather==EngineRain::WeatherPreset::Rain,"Warm automatic precipitation did not switch to rain");
            rain.SetWeatherPreset(EngineRain::WeatherPreset::Clear);
            check(!settings.automaticPrecipitation && !settings.enabled,"Manual clear did not override automatic precipitation");
            ApplyScene(original);
            std::cout<<"[Snow] PASS: precipitation active, scene persistence, dry surfaces and return to rain\n";
        }
        std::cout<<"[Editor workflow] PASS: create/delete undo/redo, material and prefab roundtrips, hierarchy, recovery, physics pause/step, trigger-door and pickup\n";
        return true;
    }catch(const std::exception& error){
        ApplyScene(original);EnginePhysics::PhysicsSystem::Get().SetPaused(true);
        std::cerr<<"[Editor workflow] FAIL: "<<error.what()<<'\n';return false;
    }
}
#endif
