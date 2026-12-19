using Abp.Domain.Entities.Auditing;
using Abp.Domain.Entities;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class Coupon : FullAuditedEntity<Guid>, IMustHaveTenant
    {
        public decimal CouponValue { get; set; }
        public decimal MinimumOrderLimit { get; set; }
        public decimal MaximumOrderLimit { get; set; }
        [MaxLength(50)]
        public string CouponIdentifier { get; set; }
        [MaxLength(20)]
        public string CustomerPhoneNumber { get; set; }
        [MaxLength(130)]
        public string CustomerName { get; set; }
        
        public Guid CustomerId { get; set; }
        public DateTime ValidTill { get; set; }
        public bool UsePercentage { get; set; }
        public Guid BranchId { get; set; }
        [MaxLength(50)]
        public string BranchName { get; set; }
        public int TenantId { get; set; }
    }
}
