! All rights reserved.
! 
! Redistribution and use in source and binary forms, with or without
! modification, are permitted provided that the following conditions are
! met:
! 
!  Redistributions of source code must retain the above copyright
! notice, this list of conditions and the following disclaimer.
!   Redistributions in binary form must reproduce the above
! copyright notice, this list of conditions and the following disclaimer
! in the documentation and/or other materials provided with the
! distribution.
!   Neither the name of original developer, nor the names of its
! contributors may be used to endorse or promote products derived from
! this software without specific prior written permission.
!
! THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
! "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
! LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
! A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
! OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
! SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
! LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
! DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
! THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
! (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
! OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
module applibrary
    implicit none; private

    public :: split_commandline_into_args

    public :: trim, &
                index, &
                unquoted

    interface
        subroutine exit_x(context)
            implicit none
            class(*), intent(inout) :: context
        end subroutine
    end interface

    type, public :: argument
        private
        character(:), allocatable, public :: chars
    contains
        procedure, private, pass(lhs) :: argument_assign_argument
        procedure, private, pass(lhs) :: argument_assign_character
        procedure, private, pass(rhs) :: character_assign_argument
        generic :: assignment(=)      => argument_assign_argument,      &  
                                            argument_assign_character,     &
                                            character_assign_argument
        procedure, private, pass(dtv) :: argument_read_formatted
        procedure, private, pass(dtv) :: argument_write_formatted
        procedure, private, pass(dtv) :: argument_read_unformatted !! Unformatted input.
        procedure, private, pass(dtv) :: argument_write_unformatted
        generic :: read (formatted)   => argument_read_formatted
        generic :: write (formatted)  => argument_write_formatted
        generic :: read (unformatted) => argument_read_unformatted
        generic :: write (unformatted)=> argument_write_unformatted
    end type

    type, public :: application
        private
        character(:), allocatable           :: username_
        character(:), allocatable           :: location_
        class(*), pointer                   :: context_ => null()
        procedure(exit_x), nopass, pointer  :: onexit_ => null()
        contains
        procedure, pass(this), public :: username => app_username
        procedure, pass(this), public :: location => app_location
        procedure, pass(this), public :: abort => app_abort
        procedure, pass(this), public :: shutdown => app_shutdown
        procedure, pass(this), public :: onexit => app_onexit
        final :: app_finalize
    end type

    interface split_commandline_into_args
        module procedure split_commandline_into_args0
        module procedure split_commandline_into_args1
        module procedure split_commandline_into_args2
        module procedure split_commandline_into_args3
    end interface

    interface trim
        module procedure :: argument_trim
    end interface

    interface index
        module procedure :: argument_index
    end interface

    contains

    function app_username(this) result(username)
        class(application), intent(inout) :: this
        !private
        character(:), allocatable :: username

        if (.not. allocated(this%username_)) then
            this%username_ = get_username()
        end if
        username = this%username_
    end function

    function app_location(this) result(location)
        class(application), intent(inout) :: this
        !private
        character(:), allocatable :: location
        integer :: n

        if (.not. allocated(this%location_)) then
            call get_command_argument(0,length=n)
            allocate(character(n) :: this%location_)
            call get_command_argument(0,value=this%location_)
        end if
        location = this%location_
    end function

    subroutine app_abort(this)
        class(application), intent(inout) :: this
#ifndef __GFORTRAN__
        interface
            subroutine abort() bind(C, name="abort")
            end subroutine
        end interface
#endif

        call app_finalize(this)
        call abort()
    end subroutine

    subroutine app_shutdown(this, code)
        class(application), intent(inout) :: this
        integer, intent(in), optional :: code

        call app_finalize(this)

        if (present(code)) then
            stop code, quiet=.true.
        else
            stop 0
        end if
    end subroutine

    subroutine app_onexit(this, context, event)
        class(application), intent(inout) :: this
        class(*), intent(in), target :: context
        procedure(exit_x) :: event

        nullify(this%context_); this%context_ => context
        nullify(this%onexit_); this%onexit_ => event
    end subroutine

    subroutine app_finalize(this)
        type(application), intent(inout) :: this
        
        if (associated(this%onexit_)) then 
            call this%onexit_(this%context_)
            nullify(this%context_)
            nullify(this%onexit_)
        end if
    end subroutine

    !> @brief The arguments of the running program, args(1) being its name.
    !! They are read one by one, as the system or the Fortran runtime has split
    !! them. The text given by GET_COMMAND cannot be split again reliably: the
    !! shell has removed the quotes from it or, as gfortran does on Windows too,
    !! the runtime has joined the arguments without them.
    function split_commandline_into_args0() result(args)
        type(argument), allocatable :: args(:)
        !private
        character(:), allocatable   :: buffer
        integer :: i, length

        allocate(args(command_argument_count() + 1))
        do i = 1, size(args)
            call get_command_argument(i - 1, length=length)
            if (allocated(buffer)) deallocate(buffer)
            allocate(character(length) :: buffer)
            if (length > 0) call get_command_argument(i - 1, value=buffer)
            args(i)%chars = buffer
        end do
    end function

    !> @brief Splits a string into arguments; a # that starts an argument starts
    !! a comment (see split_commandline_into_args3).
    function split_commandline_into_args1(commandline) result(args)
        character(*), intent(in)    :: commandline
        type(argument), allocatable :: args(:)

        args = split_commandline_into_args2(commandline, .true.)
    end function

    function split_commandline_into_args2(commandline, removeHashComments) result(args)
        character(*), intent(in)    :: commandline
        logical, intent(in)         :: removeHashComments
        type(argument), allocatable :: args(:)
        !private
        character(1), allocatable   :: dummy(:)

        args = split_commandline_into_args3(commandline, removeHashComments, dummy)
    end function

    !> @brief Splits a string, such as a line of a response file, into arguments.
    !! The result is the same on every platform. The rules are those of the
    !! Microsoft C/C++ runtime:
    !!  - Arguments are delimited by white space: spaces, tabs and line ends.
    !!  - A string surrounded by double quote marks is part of a single argument,
    !!    whatever white space it contains. It can be embedded in an argument.
    !!    The quote marks are not included in the argument, and an empty pair
    !!    of them gives an empty argument. Without a closing quote mark, the
    !!    argument extends to the end of the string.
    !!  - Within a quoted string, a pair of double quote marks is a single
    !!    literal double quote mark.
    !!  - Backslashes are literal, unless they immediately precede a double quote
    !!    mark. Then every pair of them gives one backslash, and one left over
    !!    makes the double quote mark literal.
    !! The first argument is not special: the string holds no program name.
    !!
    !! With removeHashComments, a # at the start of an argument starts a comment,
    !! up to the end of the line. Elsewhere, or in quotes, it is literal.
    !!
    !! Control characters and pipes are kept in the arguments; illegalChar lists
    !! those found, once each, and is left unallocated when there is none.
    function split_commandline_into_args3(commandline, removeHashComments, illegalChar) result(args)
        character(*), intent(in)                :: commandline
        logical, intent(in)                     :: removeHashComments
        character(1), allocatable, intent(out)  :: illegalChar(:)
        type(argument), allocatable             :: args(:)
        !private
        character(1), parameter :: SPACE = achar(32)
        character(1), parameter :: BACKSLASH = achar(92)
        character(1), parameter :: QUOTE = achar(34)
        character(1), parameter :: HASH = achar(35)
        character(1), parameter :: PIPE = achar(124)
        character(1), parameter :: LF = achar(10)
        character(*), parameter :: BLANKS = SPACE // achar(9) // LF // achar(13)
        character(:), allocatable   :: buffer
        type(argument), allocatable :: tmp(:)
        character(1) :: current
        character(33) :: found  ! the 32 control characters and the pipe
        integer :: i, j, k, n, nargs, nfound, slashes
        logical :: quoted

        n = len(commandline)
        allocate(character(n) :: buffer)
        nargs = 0
        nfound = 0
        allocate(args(8))
        i = 1
        do
            do while (i <= n)
                if (scan(commandline(i:i), BLANKS) == 0) exit
                i = i + 1
            end do
            if (i > n) exit

            if (removeHashComments .and. commandline(i:i) == HASH) then
                do while (i <= n)
                    if (commandline(i:i) == LF) exit
                    i = i + 1
                end do
                cycle
            end if

            ! One argument: its j characters are gathered in buffer.
            j = 0
            quoted = .false.
            do while (i <= n)
                current = commandline(i:i)
                if (.not. quoted .and. scan(current, BLANKS) > 0) exit
                select case (current)
                case (BACKSLASH)
                    slashes = 0
                    do while (i <= n)
                        if (commandline(i:i) /= BACKSLASH) exit
                        slashes = slashes + 1
                        i = i + 1
                    end do
                    if (quote_at(i)) then
                        buffer(j + 1:j + slashes / 2) = repeat(BACKSLASH, slashes / 2)
                        j = j + slashes / 2
                        if (mod(slashes, 2) /= 0) then
                            j = j + 1
                            buffer(j:j) = QUOTE
                            i = i + 1
                        end if
                    else
                        buffer(j + 1:j + slashes) = repeat(BACKSLASH, slashes)
                        j = j + slashes
                    end if
                case (QUOTE)
                    i = i + 1
                    if (quoted .and. quote_at(i)) then
                        j = j + 1
                        buffer(j:j) = QUOTE
                        i = i + 1
                    else
                        quoted = .not. quoted
                    end if
                case default
                    if (iachar(current) < 32 .or. current == PIPE) then
                        if (index(found(1:nfound), current) == 0) then
                            nfound = nfound + 1
                            found(nfound:nfound) = current
                        end if
                    end if
                    j = j + 1
                    buffer(j:j) = current
                    i = i + 1
                end select
            end do

            if (nargs == size(args)) call resize(2 * nargs)
            nargs = nargs + 1
            args(nargs)%chars = buffer(1:j)
        end do
        call resize(nargs)

        if (nfound > 0) then
            allocate(illegalChar(nfound))
            do i = 1, nfound
                illegalChar(i) = found(i:i)
            end do
        end if

    contains

        logical function quote_at(p)
            integer, intent(in) :: p

            quote_at = .false.
            if (p <= n) quote_at = commandline(p:p) == QUOTE
        end function

        !> Gives args another size, keeping its first nargs elements.
        subroutine resize(length)
            integer, intent(in) :: length

            allocate(tmp(length))
            do k = 1, nargs
                call move_alloc(args(k)%chars, tmp(k)%chars)
            end do
            call move_alloc(tmp, args)
        end subroutine
    end function

    function get_username() result(username)
        character(255) :: tmp
        character(:), allocatable :: username
        integer :: sts
#ifdef _WIN32
        call get_environment_variable(name="USERNAME", value=tmp, status=sts)
#else
        call get_environment_variable(name="USER", value=tmp, status=sts)
#endif
        if (sts == 0) then
            username = trim(tmp)
        end if
    end function

    pure subroutine argument_assign_argument(lhs, rhs)
        class(argument), intent(inout) :: lhs
        type(argument),  intent(in)    :: rhs

        if (allocated(rhs%chars)) lhs%chars = rhs%chars
    end subroutine

    pure subroutine argument_assign_character(lhs, rhs)
        class(argument), intent(inout) :: lhs
        character(*), intent(in)       :: rhs

        lhs%chars = rhs
    end subroutine

    pure subroutine character_assign_argument(lhs, rhs)
        character(:), allocatable, intent(inout) :: lhs
        class(argument),  intent(in)             :: rhs
        

        lhs = rhs%chars
    end subroutine

    function argument_trim(str) result(res)
        class(argument), intent(in) :: str
        character(:), allocatable   :: res
        
        res = trim(str%chars)
    end function

    integer function argument_index(str, substr, back) result(res)
        type(argument), intent(in)      :: str
        character(*), intent(in)        :: substr
        logical, optional, intent(in)   :: back
        
        res = index(str%chars, substr, back)
    end function

    subroutine argument_write_formatted(dtv, unit, iotype, v_list, iostat, iomsg)
        class(argument), intent(in) :: dtv !< The argument.
        integer, intent(in)         :: unit !< Logical unit.
        character(*), intent(in)    :: iotype !< Edit descriptor.
        integer, intent(in)         :: v_list(:) !< Edit descriptor list.
        integer, intent(out)        :: iostat !< IO status code.
        character(*), intent(inout) :: iomsg !< IO status message.

        if (allocated(dtv%chars)) then
            write (unit, '(A)', iostat=iostat, iomsg=iomsg) dtv%chars
        else
            write (unit, '(A)', iostat=iostat, iomsg=iomsg) ''
        end if
    end subroutine

    subroutine argument_read_formatted(dtv, unit, iotype, v_list, iostat, iomsg)
        class(argument), intent(inout)    :: dtv !< The argument.
        integer, intent(in)             :: unit !< Logical unit.
        character(*), intent(in)        :: iotype !< Edit descriptor.
        integer, intent(in)             :: v_list(:) !< Edit descriptor list.
        integer, intent(out)            :: iostat !< IO status code.
        character(*), intent(inout)     :: iomsg !< IO status message.
        !private
        character(:), allocatable :: buffer
        integer :: n

        inquire(unit, size=n)
        allocate(character(len=n) :: buffer)
        read (unit, '(A)', iostat=iostat, iomsg=iomsg) buffer
        dtv%chars = buffer
    end subroutine

    subroutine argument_read_unformatted(dtv, unit, iostat, iomsg)
        class(argument), intent(inout)  :: dtv !< The argument.
        integer, intent(in)             :: unit !< Logical unit.
        integer, intent(out)            :: iostat !< IO status code.
        character(*), intent(inout)     :: iomsg !< IO status message.
        !private
        character(:), allocatable :: buffer
        integer :: n

        inquire(unit, size=n)
        allocate(character(len=n) :: buffer)
        read (unit, iostat=iostat, iomsg=iomsg) buffer
        dtv%chars = buffer
        end subroutine

        subroutine argument_write_unformatted(dtv, unit, iostat, iomsg)
            class(argument), intent(in)   :: dtv !! The argument.
            integer, intent(in)           :: unit !! Logical unit.
            integer, intent(out)          :: iostat !! IO status code.
            character(*), intent(inout)   :: iomsg !! IO status message.

            if (allocated(dtv%chars)) then
                write (unit, iostat=iostat, iomsg=iomsg) dtv%chars
            else
                write (unit, iostat=iostat, iomsg=iomsg) ''
            end if
        end subroutine

    !> s without the double quotes around it. The arguments are split without
    !! their quotes: this is for text from elsewhere.
    pure function unquoted(s) result(t)
        character(*), intent(in) :: s
        character(:), allocatable :: t
        t = s
        if (len(t) >= 2) then
            if (t(1:1) == '"' .and. t(len(t):len(t)) == '"') t = t(2:len(t) - 1)
        end if
    end function
end module

#define console(name) \
program name; \
use applibrary; \
implicit none; \
type(argument), allocatable :: args(:); \
args = split_commandline_into_args(); \
if (size(args) > 1) then; \
call startup(args(2:)); \
else; \
deallocate(args); allocate(args(0));\
call startup(args); \
end if;\
contains 
#define main(args) subroutine startup(args); \
type(argument), intent(in) :: args(:); \
type(application) :: app; \
block
#define endmain end block; \
end subroutine
#define cast(var, T) \
select type (var) ;\
type is (T)
#define endcast end select