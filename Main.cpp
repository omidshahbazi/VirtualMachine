#include <numeric>
#include <string>
#include <functional>
#include <algorithm>
#include <fstream>
#include <iostream>

typedef int8_t int8;
typedef int16_t int16;
typedef int32_t int32;
typedef int64_t int64;
typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint64_t uint64;

const uint8 MaxStackCount = 2;

template<typename TypeName, uint8 MaxCount>
class Container
{
public:
	typedef std::function<bool(const TypeName&)> ForEachBody;

public:
	Container(void) :
		m_Items{},
		m_ItemCount(0)
	{
	}

protected:
	TypeName& Push(const TypeName& Type)
	{
		_ASSERT(m_ItemCount < MaxCount);

		TypeName& item = m_Items[m_ItemCount++] = Type;

		return item;
	}

public:
	void Pop(void)
	{
		_ASSERT(m_ItemCount > 0);

		m_ItemCount--;
	}

	uint8 GetCount(void) const
	{
		return m_ItemCount;
	}

	void ForEach(ForEachBody Body) const
	{
		for (uint8 i = 0; i < m_ItemCount; ++i)
			if (!Body(m_Items[i]))
				break;
	}

protected:
	TypeName m_Items[MaxCount];
	uint8 m_ItemCount;
};

class ISerializable
{
public:
	virtual void Serialize(std::ostream& Stream) const = 0;
	virtual void Deserialize(std::istream& Stream) = 0;

	virtual void DumpASCII(std::ostream& Stream) const = 0;
};

enum class Registers
{
	A = 0,
	B,
	C,
	D,

	COUNT
};

struct RegisterAddress : public ISerializable
{
	friend class RegisterSpace;

public:
	RegisterAddress(void) :
		m_Register(Registers::COUNT),
		m_Address(nullptr),
		m_Offset(0),
		m_Size(0)
	{
	}

private:
	RegisterAddress(Registers Register, void* Address, uint8 Offset, uint8 Size) :
		m_Register(Register),
		m_Address(Address),
		m_Offset(Offset),
		m_Size(Size)
	{
	}

public:
	template<typename T>
	void Set(T Value)
	{
		Copy(Value, sizeof(T));
	}

	void Copy(const RegisterAddress& Other)
	{
		Copy(Other.Get<uint64>(), Other.GetSize());
	}

	uint64 Get(void) const
	{
		uint8 dataMaskBits = m_Size * 8;
		uint64 mask = 0;
		for (uint8 i = 0; i < dataMaskBits; ++i)
			mask |= (1 << i);

		return (*(uint64*)GetAddress() & mask);
	}

	template<typename T>
	T Get(void) const
	{
		uint8 dataMaskBits = std::min<uint8>(sizeof(T), m_Size) * 8;
		uint64 mask = 0;
		for (uint8 i = 0; i < dataMaskBits; ++i)
			mask |= (1 << i);

		return (*(uint64*)GetAddress() & mask);
	}

	Registers GetRegister(void) const
	{
		return m_Register;
	}

	uint8 GetSize(void) const
	{
		return m_Size;
	}

	virtual void Serialize(std::ostream& Stream) const override
	{
		Stream << (uint8)m_Register;
		Stream << m_Offset;
		Stream << m_Size;
	}

	virtual void Deserialize(std::istream& Stream) override
	{
		_ASSERT(false);
	}

	virtual void DumpASCII(std::ostream& Stream) const override
	{
		switch (m_Size)
		{
			case sizeof(uint64) : Stream << "r"; break;
				case sizeof(uint32) : Stream << "e"; break;
		}

		Stream << (char)('a' + (uint8)m_Register);

		switch (m_Size)
		{
			case sizeof(uint8) : Stream << (m_Offset == 1 ? "h" : "l"); break;
			default: Stream << "x";
		}
	}

private:
	template<typename T>
	void Copy(T Value, uint8 Size)
	{
		memcpy(GetAddress(), &Value, std::min(Size, m_Size));
	}

	void* GetAddress(void) const
	{
		return (uint8*)m_Address + m_Offset;
	}

private:
	Registers m_Register;
	void* m_Address;
	uint8 m_Offset;
	uint8 m_Size;
};

class RegisterSpace
{
public:
	RegisterSpace(void) :
		m_Registers{}
	{
	}

	RegisterAddress GetRegisterAddress(const std::string& Name) const
	{
		const uint8 LOWER_32 = 4;
		const uint8 LOWER_16 = LOWER_32 + 2;
		const uint8 HIGHER_8 = LOWER_16;
		const uint8 LOWER_8 = HIGHER_8 + 1;

#define IMPLEMENT_CHECKS(RegisterName, Register) \
		{ \
			if (Name == "r"#RegisterName"x") \
				return GetRegisterAddress<Registers::Register, 0, 8>(); \
			if (Name == "e"#RegisterName"x") \
				return GetRegisterAddress<Registers::Register, 0, 4>(); \
			if (Name == #RegisterName"x") \
				return GetRegisterAddress<Registers::Register, 0, 2>(); \
			if (Name == #RegisterName"h") \
				return GetRegisterAddress<Registers::Register, 1, 1>(); \
			if (Name == #RegisterName"l") \
				return GetRegisterAddress<Registers::Register, 0, 1>(); \
		}
		IMPLEMENT_CHECKS(a, A);
		IMPLEMENT_CHECKS(b, B);
		IMPLEMENT_CHECKS(c, C);
		IMPLEMENT_CHECKS(d, D);

#undef IMPLEMENT_CHECKS

		_ASSERT(false);
	}

	RegisterAddress GetRegisterAddress(Registers Register, uint8 Offset, uint8 Size) const
	{
		return RegisterAddress(Register, (void*)&m_Registers[(uint8)Register], Offset, Size);
	}

private:
	template<Registers Register, uint8 Offset, uint8 Size>
	RegisterAddress GetRegisterAddress(void) const
	{
		return GetRegisterAddress(Register, Offset, Size);
	}

private:
	uint64 m_Registers[(int8)Registers::COUNT];
};

class InstructionStack : public Container<RegisterAddress, MaxStackCount>, public ISerializable
{
public:
	InstructionStack(const RegisterSpace* RegisterSpace) :
		m_RegisterSpace(RegisterSpace)
	{
	}

	void Push(const std::string& Name)
	{
		Container::Push(m_RegisterSpace->GetRegisterAddress(Name));
	}

	RegisterAddress Get(uint8 Index)
	{
		_ASSERT(Index < m_ItemCount);

		return m_Items[Index];
	}

	virtual void Serialize(std::ostream& Stream) const override
	{
		Stream << m_ItemCount;

		ForEach([&Stream](auto regAdd)
			{
				regAdd.Serialize(Stream);

				return true;
			});
	}

	virtual void Deserialize(std::istream& Stream) override
	{
		uint8 count;
		Stream >> count;

		for (int i = 0; i < count; ++i)
		{
			uint8 reg;
			Stream >> reg;

			uint8 offset;
			Stream >> offset;

			uint8 size;
			Stream >> size;

			Container::Push(m_RegisterSpace->GetRegisterAddress((Registers)reg, offset, size));
		}
	}

	virtual void DumpASCII(std::ostream& Stream) const override
	{
		bool isFirst = true;

		ForEach([&isFirst, &Stream](auto regAdd)
			{
				if (!isFirst)
					Stream << ",";
				isFirst = false;

				regAdd.DumpASCII(Stream);

				return true;
			});
	}

private:
	const RegisterSpace* m_RegisterSpace;
};

class InstructionDefinition : public ISerializable
{
public:
	typedef std::function<void(InstructionStack&)> Function;

public:
	InstructionDefinition(uint8 Code, const std::string& Name, uint8 RequiredStackCount, Function Function) :
		m_Code(Code),
		m_Name(Name),
		m_RequiredStackCount(RequiredStackCount),
		m_Function(Function)
	{
	}

	void operator()(InstructionStack& Stack) const
	{
		_ASSERT(Stack.GetCount() == m_RequiredStackCount);

		m_Function(Stack);
	}

	const std::string& GetName(void) const
	{
		return m_Name;
	}

	uint8 GetRequiredStackCount(void) const
	{
		return m_RequiredStackCount;
	}

	virtual void Serialize(std::ostream& Stream) const override
	{
		Stream << m_Code;
	}

	virtual void Deserialize(std::istream& Stream) override
	{
		Stream >> m_Code;
	}

	virtual void DumpASCII(std::ostream& Stream) const override
	{
		Stream << m_Name;
	}

private:
	uint8 m_Code;
	std::string m_Name;
	uint8 m_RequiredStackCount;
	Function m_Function;
};

class InstructionsRegistry : public Container<InstructionDefinition*, 10>
{
public:
	InstructionsRegistry(void)
	{
		Push("mov", 2, [](auto stack)
			{
				auto arg0 = stack.Get(0);
				auto arg1 = stack.Get(1);

				arg0.Copy(arg1);
			});

		Push("add", 2, [](auto stack)
			{
				auto arg0 = stack.Get(0);
				auto arg1 = stack.Get(1);

				arg0.Set(arg0.Get<uint64>() + arg1.Get<uint64>());
			});

		Push("mul", 2, [](auto stack)
			{
				auto arg0 = stack.Get(0);
				auto arg1 = stack.Get(1);

				arg0.Set(arg0.Get<uint64>() * arg1.Get<uint64>());
			});
	}

	const InstructionDefinition* Get(uint8 Code) const
	{
		_ASSERT(Code <= m_ItemCount);

		return m_Items[Code - 1];
	}

	const InstructionDefinition* Get(const std::string& Name) const
	{
		InstructionDefinition* result = nullptr;

		ForEach([&result, &Name](auto insDef)
			{
				if (insDef->GetName() != Name)
					return true;

				result = insDef;
				return false;
			});

		return result;
	}

private:
	void Push(const std::string& Name, uint8 RequiredStackCount, InstructionDefinition::Function Function)
	{
		Container::Push(new InstructionDefinition(m_ItemCount + 1, Name, RequiredStackCount, Function));
	}
};

class Instruction : public ISerializable
{
public:
	Instruction(const InstructionsRegistry* InstructionRegistry, const RegisterSpace* RegisterSpace) :
		m_InstructionsRegistry(InstructionRegistry),
		m_RegisterSpace(RegisterSpace),
		m_InstructionDefinition(nullptr),
		m_InstructionStack(m_RegisterSpace)
	{
	}

	void SetInstructionDefinition(const InstructionDefinition* InstructionDefinition)
	{
		_ASSERT(InstructionDefinition != nullptr);

		m_InstructionDefinition = InstructionDefinition;
	}

	const InstructionDefinition* GetInstructionDefinition(void) const
	{
		return m_InstructionDefinition;
	}

	void PushArgument(const std::string& Name)
	{
		m_InstructionStack.Push(Name);
	}

	void operator()(void) const
	{
		(*m_InstructionDefinition)(m_InstructionStack);
	}

	virtual void Serialize(std::ostream& Stream) const override
	{
		m_InstructionDefinition->Serialize(Stream);

		m_InstructionStack.Serialize(Stream);
	}

	virtual void Deserialize(std::istream& Stream) override
	{
		uint8 insCode;
		Stream >> insCode;

		//TODO: Just a temporary thing to get rid of the issue with the stream >> operator which reads one more byte at the end of the stream
		if (insCode > 10)
			return;

		SetInstructionDefinition(m_InstructionsRegistry->Get(insCode));

		m_InstructionStack.Deserialize(Stream);
	}

	virtual void DumpASCII(std::ostream& Stream) const override
	{
		m_InstructionDefinition->DumpASCII(Stream);

		Stream << '\t';

		m_InstructionStack.DumpASCII(Stream);
	}

private:
	const InstructionsRegistry* m_InstructionsRegistry;
	const RegisterSpace* m_RegisterSpace;
	const InstructionDefinition* m_InstructionDefinition;
	mutable InstructionStack m_InstructionStack;
};

class Program : public Container<Instruction*, 100>
{
public:
	Program(const RegisterSpace* RegisterSpace, const InstructionsRegistry* InstructionsRegistry) :
		m_RegisterSpace(RegisterSpace),
		m_InstructionsRegistry(InstructionsRegistry),
		m_Instruction(nullptr)
	{
	}

	void BeginInstruction(const std::string& Name)
	{
		_ASSERT(m_Instruction == nullptr);

		m_Instruction = new Instruction(m_InstructionsRegistry, m_RegisterSpace);
		m_Instruction->SetInstructionDefinition(m_InstructionsRegistry->Get(Name));
	}

	void PushArgument(const std::string& Name)
	{
		_ASSERT(m_Instruction != nullptr);

		m_Instruction->PushArgument(Name);
	}

	void EndInstruction(void)
	{
		_ASSERT(m_Instruction != nullptr);

		Push(m_Instruction);

		m_Instruction = nullptr;
	}

	void Run(void) const
	{
		_ASSERT(m_ItemCount != 0);

		uint8 index = 0;
		while (index < m_ItemCount)
			(*m_Items[index++])();
	}

	void Serialize(std::ostream& Stream) const
	{
		ForEach([&Stream](auto ins)
			{
				ins->Serialize(Stream);

				return true;
			});
	}

	void Deserialize(std::istream& Stream)
	{
		while (Stream.good())
		{
			Instruction* ins = new Instruction(m_InstructionsRegistry, m_RegisterSpace);
			ins->Deserialize(Stream);

			//TODO: Just a temporary thing to get rid of the issue with the stream >> operator which reads one more byte at the end of the stream
			if (ins->GetInstructionDefinition() == nullptr)
				break;

			Push(ins);
		}
	}

	void Print(void) const
	{
		ForEach([](auto ins)
			{
				ins->DumpASCII(std::cout);

				std::cout << std::endl;

				return true;
			});
	}

private:
	const RegisterSpace* m_RegisterSpace;
	const InstructionsRegistry* m_InstructionsRegistry;
	Instruction* m_Instruction;
};

class VirtualMachine
{
public:
	VirtualMachine(void)
	{

	}

	//void RunInstruction(const std::string&)

	RegisterSpace* GetRegisterSpace(void)
	{
		return &m_RegisterSpace;
	}

	const RegisterSpace* GetRegisterSpace(void) const
	{
		return &m_RegisterSpace;
	}

	const InstructionsRegistry* GetInstructionsRegistry(void) const
	{
		return &m_InstructionsRegistry;
	}

private:
	RegisterSpace m_RegisterSpace;
	InstructionsRegistry m_InstructionsRegistry;
};

void main()
{
	VirtualMachine vm;

	vm.GetRegisterSpace()->GetRegisterAddress("ch").Set<int8>(10);
	vm.GetRegisterSpace()->GetRegisterAddress("dl").Set<int8>(20);

	Program p(vm.GetRegisterSpace(), vm.GetInstructionsRegistry());

#if 1
	p.BeginInstruction("mov");
	p.PushArgument("eax");
	p.PushArgument("ch");
	p.EndInstruction();

	p.BeginInstruction("mov");
	p.PushArgument("ebx");
	p.PushArgument("dl");
	p.EndInstruction();

	p.BeginInstruction("add");
	p.PushArgument("eax");
	p.PushArgument("ebx");
	p.EndInstruction();

	p.BeginInstruction("mul");
	p.PushArgument("eax");
	p.PushArgument("ebx");
	p.EndInstruction();

	p.BeginInstruction("mov");
	p.PushArgument("bl");
	p.PushArgument("eax");
	p.EndInstruction();

	std::fstream stream;
	stream.open("Test.bin", std::ios_base::out | std::ios_base::binary);
	p.Serialize(stream);
	stream.close();
#else
	std::fstream stream;
	stream.open("Test.bin", std::ios_base::in | std::ios_base::binary);
	p.Deserialize(stream);
	stream.close();
#endif

	p.Print();

	p.Run();

	_ASSERT(vm.GetRegisterSpace()->GetRegisterAddress("bl").Get<int8>() == 255);
}