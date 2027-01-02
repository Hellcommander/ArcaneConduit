#include "../src/CreatureDatabase.h"
#include <iostream>
#include <cassert>
int main(){
    std::vector<CreatureDB::File> files;
    std::vector<std::filesystem::path> paths;
    std::ifstream list("profile.txt");
    std::string path;
    while(std::getline(list,path)) {
        paths.emplace_back(path);
        files.push_back({paths.back().filename().string(),unsigned(files.size())<<24,0xffffffu});
    }
    assert(!files.empty());
    CreatureDB::Rows rows;
    unsigned failed=0;
    for(unsigned i=0;i<files.size();++i) {
        if(!CreatureDB::Read(paths[i],files[i],files,rows)) {++failed;std::cout<<"Failed "<<files[i].name<<"\n";}
    }
    std::ofstream log("native-attacks.txt");
    unsigned count=0;
    bool kitten=false;
    for(auto& [id,row]:rows){
        if(row.id=="Arc_Race_RoboKitten") kitten=true;
        for(auto& key:row.attacks){++count;log<<row.id<<" "<<key<<"\n";}
    }
    std::cout<<files.size()<<" plugins, "<<rows.size()<<" sets, "<<count<<" events, "<<failed<<" unread\n";
    assert(kitten && !failed);
}
