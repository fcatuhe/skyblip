module UsersHelper
  def user_role(user) = user.admin? ? admin_status(user.role, :alert) : user.role
end
