#include <iostream>
#include<string>
using namespace std;
/****** 
* һ��
	auto�Զ��Ƶ����ͣ�auto�����ı�����������г�ʼ��,�������Ҫ���εı�����ֵ
	��������������ָ������������ͣ�����const volatile�ؼ��֡���Ϊָ������û���ԭ������������������ԭ����
	��const��volatile����
	const int b =10;
	auto& a = b;
�� auto�����õĳ�����
   1.�����βδ���  void func(auto a)
   2.����������ķǾ�̬��Ա�����ĳ�ʼ������Ϊ��ķǾ�̬��Ա�����������࣬�����ڶ���������󴴽�
   PS����ľ�̬�ǳ�����Ա�������������ʼ���������ξ�̬������Ա�����������ڳ�ʼ������Ϊconst���趨��ʱ��ʼ��
   class Stu{
			auto a =10; ��
			static auto a = 10; ��
			static const auto a =10;
   }
   3.�޷���������
   4.����ʹ��auto �Ƶ�ģ�����
   Template<typename T>
   class Test{
		T a;
   }
   int main(){
   Test<int> t1;
   Test<auto> t=t1;��
   }
*/
class T1 {
public:static string func() {
		return "Hello!";
	}
};
class T2 {
public:static int func() {
	return 100;
}
};
template<class T,typename p>
void test(void) {
	p val = T::func(); //���� auto it = T::func();
	cout << val << endl;
}
int main() {
	test<T1,string>();
	test<T2,int>();
	system("pause");
}