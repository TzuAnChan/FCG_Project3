#include <memory>
#include <iostream>
#include <windows.h>
#undef near
#undef far

#include <App/App.h>

int main()
{
	char exePath[MAX_PATH];
	GetModuleFileNameA(NULL, exePath, MAX_PATH);
	std::string exeDir(exePath);
	SetCurrentDirectoryA(exeDir.substr(0, exeDir.find_last_of("\\/")).c_str());

	std::cout << "App start!" << std::endl;

	std::unique_ptr<CG::App> app = std::make_unique<CG::App>();

	app->Initialize();

	app->Loop();
	
	app->Terminate();

	std::cout << "App end!" << std::endl;

	return 0;
}